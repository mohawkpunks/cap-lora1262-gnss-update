#!/usr/bin/env python3
"""AT6668 更新キット: Cardputer ADV + Cap LoRa-1262 で災危通報を受信できるようにする。

start.bat から起動する。番号を選ぶと、その作業だけを行う。
機器を書き換える作業の前には必ず確認し、y と入力されたときだけ進む。
"""
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import time
import unicodedata
import zipfile
from pathlib import Path

import serial
from serial.tools import list_ports

HERE = Path(__file__).resolve().parent
os.chdir(HERE)
sys.path.insert(0, str(HERE))
BRIDGE = HERE / "fw_bridge.merged.bin"
BACKUPS = HERE / "backup"
STATE = HERE / "state.json"
OFFICIAL = HERE / "official"  # 公式の更新ツールとファームウェアを入れる場所
GUIDE_URL = "https://docs.m5stack.com/ja/guide/common/at6668_internal_fw_upgrade"
UBF_NAME = "AT6668-ATGM336H_6N74_V6380_20260525-2800.ubf"
UBF_SHA = "9220d0ef77ebbf5d1a7e16d9fb8cffe8c071d14326eb031f94da78a1993c1e42"
TOOL_NAME = "GnssToolKit3.exe"
TOOL_SHA = "8f132c971c5363b05d148e7a8f3863aaa18c4068c06b4d332c2a5cf541e0b24f"
FLASH_SIZE = 8 * 1024 * 1024
PID_BRIDGE, PID_ROM = 0x1002, 0x1001


class Stop(Exception):
    """この作業を安全に中止する。"""


def sha256(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def load_state():
    return json.loads(STATE.read_text("utf-8")) if STATE.exists() else {}


def save_state(**kw):
    STATE.write_text(json.dumps({**load_state(), **kw}, ensure_ascii=False, indent=1), "utf-8")


def confirm(question):
    print(f"\n{question}")
    # 日本語入力のままの全角「ｙ」も受け付ける。Enter だけなら中止
    if unicodedata.normalize("NFKC", input("進めますか？ [y/N]: ")).strip().lower() not in ("y", "yes"):
        raise Stop("中止しました。何も変えていません。")


def find(pid):
    return [p for p in list_ports.comports() if p.vid == 0x303A and p.pid == pid]


def bridge_port():
    ports = find(PID_BRIDGE)
    if len(ports) != 1:
        raise Stop("更新用ブリッジが見つかりません（または2台以上あります）。\n"
                   "ブートモード（画面が真っ暗）なら、電源を切り、G0 を押さずに入れ直してください。\n"
                   "USB も確かめ、まだなら先に 2 を行ってください。")
    return ports[0].device


def loader_port():
    """書き込みに使えるポート。ブリッジは自動リセットを受けないので G0 が要る。"""
    ports = find(PID_ROM)
    if not ports:
        print("\nブートモードにしてください:\n"
              "  1. USB ケーブルを抜き、電源スイッチを切る\n"
              "  2. G0 ボタンを押したまま USB ケーブルを挿し、電源を入れる\n"
              "  3. 2秒たったら G0 を離す（画面は真っ暗で正常）")
        input("できたら Enter: ")
        time.sleep(2)
        ports = find(PID_ROM)
    if len(ports) != 1:
        raise Stop("書き込み用のポートが1つに決まりません。\n"
                   "ほかの ESP32 機器を外し、Cardputer だけをつないでください。")
    return ports[0].device


def esptool(port, *args, after="watchdog-reset", stub=True):
    cmd = [sys.executable, "-m", "esptool", "--chip", "esp32s3", "--port", port, "--after", after]
    if not stub:
        cmd.append("--no-stub")
    cmd += [str(a) for a in args]
    print(">", " ".join(cmd[2:]), flush=True)
    return subprocess.run(cmd).returncode == 0


def check_board(port):
    out = subprocess.run([sys.executable, "-m", "esptool", "--chip", "esp32s3", "--port", port,
                          "--after", "no-reset", "flash-id"],
                         capture_output=True, text=True, encoding="utf-8", errors="replace")
    if out.returncode != 0 or not re.search(r"flash size:\s*8MB", out.stdout):
        print(out.stdout[-800:], out.stderr[-800:])
        raise Stop("ESP32-S3（フラッシュ8MB）と確認できませんでした。\n"
                   "ほかのソフトがポートを使っていないか、つないだ機器が正しいか確かめてください。")


def nmea(body):
    x = 0
    for ch in body.encode():
        x ^= ch
    return f"${body}*{x:02X}\r\n".encode()


def query(port):
    """GNSS の版と型番を尋ねる（読むだけ）。"""
    s = serial.Serial()
    s.port, s.baudrate, s.timeout = port, 115200, 0.2
    s.dtr, s.rts = True, False
    try:
        s.open()
    except serial.SerialException:
        raise Stop(f"{port} を開けません。GnssToolKit3 などを閉じてください。") from None
    found, buf, start, asked = {}, b"", time.time(), 0
    with s:
        while time.time() - start < 12 and len(found) < 2:
            if time.time() - start > 2 + asked * 2 and asked < 4:
                s.write(nmea(f"PCAS06,{asked % 2}"))
                asked += 1
            buf += s.read(2048)
            for key in ("SW", "HW"):
                m = re.search(rf"\$GPTXT,[^\r\n]*{key}=([^*\r\n]+)\*".encode(), buf)
                if m:
                    found[key] = m[1].decode("ascii", "replace")
    if len(found) < 2:
        raise Stop("GNSS から返事がありません。Cap がしっかり付いているか確かめ、\n"
                   "Cardputer の電源を入れ直してから、もう一度試してください。")
    return found["SW"], found["HW"]


def version_tuple(sw):
    m = re.search(r"V(\d+(?:\.\d+)+)", sw)
    return tuple(int(x) for x in m[1].split(".")) if m else ()


# ---------------------------------------------------------------- 作業

def do_backup():
    """1"""
    if find(PID_BRIDGE):
        raise Stop("もう更新用ブリッジが入っています。今バックアップしても、元のアプリは残りません。")
    port = loader_port()
    check_board(port)
    BACKUPS.mkdir(exist_ok=True)
    path = BACKUPS / time.strftime("cardputer_%Y%m%d_%H%M%S.bin")
    print(f"\n{port} から 8MB を読み出します（数分。機器の中身は変えません）")
    if not esptool(port, "read-flash", 0, hex(FLASH_SIZE), path, after="no-reset"):
        print("止まったので、遅いけれど確実な方法でやり直します")
        if not esptool(loader_port(), "read-flash", 0, hex(FLASH_SIZE), path,
                       after="no-reset", stub=False):
            path.unlink(missing_ok=True)
            raise Stop("読み出せませんでした。USB ケーブルや差し込み口を変えてみてください。")
    if path.stat().st_size != FLASH_SIZE or not esptool(loader_port(), "verify-flash", 0, path):
        path.rename(path.with_suffix(".bad"))
        raise Stop("機器の中身と一致しませんでした。このバックアップは使えません。")
    save_state(backup=path.name, backup_sha=sha256(path))
    print(f"\n完了: {path}\nWi-Fi のパスワードや通信の暗号鍵が入っていることがあります。人に渡さないでください。")


def checked_backup():
    st = load_state()
    path = BACKUPS / st.get("backup", "-")
    if not path.is_file() or sha256(path) != st.get("backup_sha"):
        return None
    return path


def do_bridge():
    """2"""
    want = (HERE / "fw_bridge.sha256").read_text().split()[0]
    if sha256(BRIDGE) != want:
        raise Stop("ブリッジのファイルが壊れています。キットを入手し直してください。")
    if not checked_backup():
        raise Stop("正しいバックアップがありません。元に戻せなくなるので、先に 1 を行ってください。")
    port = loader_port()
    check_board(port)
    confirm(f"{port} の Cardputer ADV に更新用ブリッジを書き込みます。今のアプリは消えます。\n"
            "（Cardputer ADV 以外の機器には書き込まないでください）")
    if not esptool(port, "write-flash", 0, BRIDGE):
        raise Stop("書き込みに失敗しました。もう一度 2 を行ってください。")
    save_state(rehearsal=None)
    for _ in range(20):
        time.sleep(1)
        if find(PID_BRIDGE):
            print(f"\n完了: ブリッジが {bridge_port()} で動いています。")
            return
    print("\n書き込みは終わりました。電源を入れ直し、画面に「更新用ブリッジ」と出るか見てください。")


def do_version():
    """3"""
    sw, hw = query(bridge_port())
    print(f"\n版: {sw}\n型番: {hw}")
    if version_tuple(sw) >= (6, 3, 8, 0):
        print("V6.3.8.0 以上です。更新は不要です。6 の受信テストに進めます。")
    else:
        print("V6.3.8.0 より古い版です。災危通報には更新が必要です。")


def do_rehearsal():
    """4"""
    import bridge_test
    port = bridge_port()
    sw, hw = query(port)
    if not hw.startswith("ATGM336H") or "URANUS6" not in sw:
        raise Stop(f"想定と違う GNSS です（{sw} / {hw}）。このキットでは更新しないでください。")
    print("\n約7分かかります。ケーブルに触らないでください。GNSS の中身は書き換えません。")
    bridge_test.results.clear()
    save_state(rehearsal=None)
    for test in (bridge_test.t2, bridge_test.t3, bridge_test.t5):
        test(port)
        if not all(ok for _, ok in bridge_test.results):
            raise Stop("不合格がありました。更新はしないでください。\n"
                       "電源を入れ直し、ケーブルを変えて、もう一度試してください。")
    n = input("\nCardputer の画面の「欠け:」の数字を入力してください: ").strip()
    if n != "0":
        raise Stop("「欠け」が 0 ではないので不合格です。更新はしないでください。")
    save_state(rehearsal=bridge_id())
    print("\n全部合格です。5 に進めます。")


def bridge_id():
    return sha256(BRIDGE)


def official_files():
    """公式の更新ツールとファームウェアを official フォルダから探す。zip のままなら展開する。"""
    OFFICIAL.mkdir(exist_ok=True)
    for z in OFFICIAL.glob("*.zip"):
        dest = OFFICIAL / z.stem
        if dest.exists():
            continue
        part = OFFICIAL / (z.stem + ".part")
        shutil.rmtree(part, ignore_errors=True)
        print(f"展開しています: {z.name}")
        try:
            with zipfile.ZipFile(z) as f:
                f.extractall(part)
        except zipfile.BadZipFile:
            raise Stop(f"{z.name} が壊れています。ダウンロードし直してください。") from None
        part.rename(dest)
    tools = sorted(OFFICIAL.rglob(TOOL_NAME), key=lambda p: sha256(p) != TOOL_SHA)
    ubfs = list(OFFICIAL.rglob("*.ubf"))
    good = [p for p in ubfs if sha256(p) == UBF_SHA]
    if not tools or not good:
        lack = [] if tools else ["更新ツール GnssToolKit3"]
        if not good:
            lack.append(f"ファームウェア {UBF_NAME}" + ("（今あるものは V6.3.8.0 の公式ファイルと中身が違います）" if ubfs else ""))
        raise Stop("次のものが見つかりません。\n - " + "\n - ".join(lack) +
                   f"\n公式ページからダウンロードし、zip のまま次のフォルダに入れてから、もう一度 5 を選んでください。\n"
                   f"  公式ページ: {GUIDE_URL}\n  入れる場所: {OFFICIAL}")
    if sha256(tools[0]) != TOOL_SHA:
        confirm("更新ツールが、作者が確かめた版（3.0.159）と違います。画面や動きが説明と違うことがあります。")
    return tools[0], good[0]


def open_tool(tool):
    """更新ツールを開く。開くだけで、更新は始まらない。"""
    try:
        os.startfile(tool, cwd=str(tool.parent))
        print("\nGnssToolKit3 を開きました。")
    except OSError as e:
        print(f"\n自動で開けませんでした（{e}）。次のファイルをダブルクリックしてください。\n  {tool}")


def do_update_guide():
    """5"""
    if load_state().get("rehearsal") != bridge_id():
        raise Stop("先に 4 のリハーサルに合格してください。")
    port = bridge_port()
    sw, hw = query(port)
    if version_tuple(sw) >= (6, 3, 8, 0):
        raise Stop(f"もう {sw} です。更新は不要です。")
    if sys.platform != "win32":
        raise Stop("公式の更新ツールは Windows 専用です。Windows の PC で行ってください。")
    tool, ubf = official_files()
    print(f"""
更新ツールとファームウェアがそろいました。ファームウェアは公式のものと同じです。

【先に知っておくこと】
 - Cap LoRa-1262 は公式ガイドの対象機器に載っていません。成功を確認したのは作者の1台だけです。
 - 失敗して GNSS が動かなくなったとき、確実に直す方法は公式ガイドにありません。
 - 更新の途中で PC が止まると、GNSS が壊れるおそれがあります。
   PC のスリープを「なし」にし、ノート PC は電源につないで、ふたを閉じないでください。
   Windows Update の再起動待ちなら、先に再起動を済ませてください。
 - Cardputer を充電しておいてください。""")
    confirm("ここから先は引き返せません。失敗すると GNSS が動かなくなり、直せないことがあります。\n"
            "キットのバックアップで GNSS は戻せません。それでも更新しますか？")
    print(f"""
【手順】画面の説明は README.md の「5」にあります
 1. このあと自動で開く GnssToolKit3 で、{port} と 115200 を選ぶ（下に B/s の数字が出れば接続中）
 2. 工具(T) メニューの上から2番目「升级导航代码」を押す
    すぐ下の Update GNSS code(FLASH) と 升级AT300系列代码 は押さない
 3. 次のファイルを開く。開くとすぐ更新が始まり、途中ではやめられない
    {ubf}
 4. 「升级成功!」が出るまで、ケーブル・電源・ツールに触らない
 5. 「退出」を押してツールを閉じ、Cardputer の電源スイッチを切って入れ直す
 6. このキットの 3 で V6.3.8.0 になったか確かめる

エラーが出ても、すぐに電源を切らず、画面を記録してください。
このキットはもうポートを使っていません。窓は開いたままにしてください。""")
    input("\n読み終わったら Enter（GnssToolKit3 を開きます。開くだけでは更新は始まりません）: ")
    open_tool(tool)
    input("更新が終わり、GnssToolKit3 を閉じて、Cardputer の電源を入れ直したら Enter: ")
    print("3 を選んで、V6.3.8.0 になったか確かめてください。")


def check_tool():
    """更新ツールが開くかだけを試す（機器はつながない）。"""
    if find(PID_BRIDGE) or find(PID_ROM):
        raise Stop("機器を誤って更新しないように、Cardputer の USB を抜いてから、もう一度試してください。")
    tool, ubf = official_files()
    print(f"更新ツール: {tool}\nファームウェア: {ubf}\nどちらも見つかりました。")
    if sys.platform == "win32":
        open_tool(tool)


def do_receive():
    """6"""
    port = bridge_port()
    sw, _ = query(port)
    if version_tuple(sw) < (6, 3, 8, 0):
        raise Stop(f"今の版は {sw} です。V6.3.8.0 に更新してから行ってください。")
    print("\n空（できれば南）がよく見える場所に置き、Cap を空に向けてください。")
    input("置けたら Enter（10分間受信します）: ")
    subprocess.run([sys.executable, "l1s_test.py", port, "enable", "600"], check=True)
    log = max(Path("logs").glob("l1s_enable_*.lines.txt"), key=lambda p: p.stat().st_mtime)
    show_messages(log)


def show_messages(log):
    import azarashi
    seen = {}
    for line in Path(log).read_text("utf-8").splitlines():
        m = re.search(r"CRC_OK=True (\$QZQSM,\d+,([0-9A-F]{63})\*[0-9A-F]{2})", line)
        if m:
            seen.setdefault(m[2][2:54], []).append(m[1])  # 先頭と末尾は繰り返しごとに変わる
    print(f"\n==== 受信した災危通報: {sum(map(len, seen.values()))}件（{len(seen)}種類）====")
    for frames in seen.values():
        try:
            text = azarashi.decode(frames[0])
        except Exception as e:  # 解読できない種類があっても残りは表示する
            text = f"解読できませんでした（{type(e).__name__}）: {frames[0]}"
        print(f"\n---- {len(frames)}件 ----\n{text}")
    if not seen:
        print("電文は届きませんでした。もっと空の見える場所で試してください。")


def do_restore():
    """7"""
    path = checked_backup()
    if not path:
        raise Stop("正しいバックアップがありません。")
    print("\n※ 元のアプリが Meshtastic などの場合、起動すると LoRa が電波を出します。\n"
          "   LoRa アンテナを付けずに起動すると壊れるおそれがあります。")
    confirm("LoRa アンテナを付けましたか？ 付けてあれば、バックアップを書き戻します。")
    port = loader_port()
    check_board(port)
    if not esptool(port, "write-flash", 0, path):
        raise Stop("書き戻しに失敗しました。もう一度 7 を行ってください。")
    save_state(rehearsal=None)
    print("\n元に戻しました。GNSS の版は新しいままです。")


MENU = [("元のアプリをバックアップする", do_backup),
        ("更新用ブリッジを書き込む", do_bridge),
        ("GNSS の版を確かめる", do_version),
        ("リハーサル（約7分）", do_rehearsal),
        ("GNSS を更新する（ファイルの照合と手順の案内）", do_update_guide),
        ("災危通報を受信してみる（10分）", do_receive),
        ("元のアプリに戻す", do_restore)]


def main():
    while True:
        print("\n======== AT6668 更新キット ========")
        print("上から順に進めてください。")
        for i, (label, _) in enumerate(MENU, 1):
            print(f"  {i}. {label}")
        print("  0. 終わる")
        choice = input("番号: ").strip()
        if choice == "0":
            return
        if not choice.isdigit() or not 1 <= int(choice) <= len(MENU):
            continue
        try:
            MENU[int(choice) - 1][1]()
        except Stop as e:
            print(f"\n[中止] {e}")
        except (serial.SerialException, subprocess.CalledProcessError, OSError) as e:
            print(f"\n[エラー] {e}\n接続を確かめて、もう一度試してください。")


if __name__ == "__main__":
    try:
        if sys.argv[1:] == ["check-tool"]:
            check_tool()
        else:
            main()
    except Stop as e:
        print(f"\n[中止] {e}")
    except (KeyboardInterrupt, EOFError):
        print("\n終わります。")
