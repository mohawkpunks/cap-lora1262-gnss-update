"""azarashi（MIT、NBTK さん）のコード表から C++ の表（firmware/src/core/tables_gen.cpp）を作る。

  .venv/Scripts/python tools/gen_tables.py

表は手で写さない。azarashi の版を上げたら、これを動かし直して test/compare.py で確かめる。
"""
import importlib
import importlib.metadata
import os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "firmware", "src", "core")

DCR = "azarashi.definitions.qzss.dcr."
CAMF = "azarashi.definitions.camf."
DCX = "azarashi.definitions.qzss.dcx."
# (C++ の名前, モジュール, 変数)
TABLES = [(n, DCR + n, n) for n in """
    report_classification information_type disaster_category notification_on_disaster_prevention
    epicenter_and_hypocenter eew_forecast_region seismic_intensity_lower_limit seismic_intensity_upper_limit
    long_period_ground_motion_lower_limit long_period_ground_motion_upper_limit seismic_intensity prefecture
    information_serial_code tsunami_warning_code tsunami_height tsunami_forecast_region volcanic_warning_code
    volcano_name local_government ash_fall_warning_type ash_fall_warning_code expected_ash_fall_time
    weather_warning_state weather_related_disaster_sub_category weather_forecast_region flood_warning_level
    flood_forecast_region marine_warning_code marine_forecast_region typhoon_reference_time_type
    typhoon_scale_category typhoon_intensity_category""".split()]
TABLES += [
    ("tsunamigenic_potential_en", DCR + "tsunamigenic_potential", "tsunamigenic_potential_en"),
    ("northwest_pacific_tsunami_height_en", DCR + "northwest_pacific_tsunami_height",
     "northwest_pacific_tsunami_height_en"),
    ("coastal_region_en", DCR + "coastal_region", "coastal_region_en"),
    ("a2_country_region_name", CAMF + "a2_country_region_name", "a2_country_region_name"),
    ("a4_hazard_type", CAMF + "a4_hazard_category_and_type", "a4_hazard_type"),
    ("a11_japanese_library_ja", CAMF + "a11_japanese_library", "a11_japanese_library_ja"),
    ("a11_international_library_a", CAMF + "a11_international_library", "a11_international_library"),
    ("a11_international_library_b", CAMF + "a11_international_library", "a11_international_library_b"),
    ("ex1_target_area_code_ja", DCX + "ex1_target_area_code", "ex1_target_area_code_ja"),
]


def q(s):
    if s is None:
        return "nullptr"
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n") + '"'


def main():
    ver = importlib.metadata.version("azarashi")
    head = ("// tools/gen_tables.py が作ったファイル。手で直さない。\n"
            "// 元：azarashi %s  https://github.com/nbtk/azarashi\n"
            "// Copyright (c) 2022 NBTK, MIT License（全文は third_party/azarashi/LICENSE）\n" % ver)
    h = [head + '#pragma once\n#include "table.h"\n\nnamespace tbl {\n']
    c = [head + '#include "tables_gen.h"\n\nnamespace tbl {\n']
    total = 0
    for name, mod, var in TABLES:
        t = getattr(importlib.import_module(mod), var)
        assert t.undefined is None or t.undefined.count("%d") == 1, name
        items = sorted(t.items())
        total += len(items)
        c.append("static const Entry %s_e[] = {" % name)
        c += ["    {%dULL, %s}," % (k, q(v)) for k, v in items]
        c.append("};")
        pre, div = "nullptr", 0
        if t.prefix:
            # 番号の上の桁から「北海道の市町村(…)」のような名前にする。割る数は元の lambda に合わせて確かめる
            div = {"local_government": 10 ** 5, "flood_forecast_region": 10 ** 10}[name]
            assert all(t.prefix_extractor(k * div + div - 1) == k for k in t.prefix)
            pi = sorted(t.prefix.items())
            c.append("static const Entry %s_p[] = {" % name)
            c += ["    {%dULL, %s}," % (k, q(v)) for k, v in pi]
            c.append("};")
            pre = name + "_p"
        np = len(t.prefix) if t.prefix else 0
        c.append("const Table %s = {%s_e, %d, %s, %s, %d, %dULL};\n" % (name, name, len(items), q(t.undefined), pre, np, div))
        h.append("extern const Table %s;" % name)
    c.append("} // namespace tbl")
    h.append("\n} // namespace tbl")
    for fn, lines in (("tables_gen.h", h), ("tables_gen.cpp", c)):
        with open(os.path.join(OUT, fn), "w", encoding="utf-8", newline="\n") as f:
            f.write("\n".join(lines) + "\n")
    print("azarashi %s: %d tables, %d entries" % (ver, len(TABLES), total))


main()
