// tools/gen_tables.py が作ったファイル。手で直さない。
// 元：azarashi 0.17.1  https://github.com/nbtk/azarashi
// Copyright (c) 2022 NBTK, MIT License（全文は third_party/azarashi/LICENSE）
#pragma once
#include "table.h"

namespace tbl {

extern const Table report_classification;
extern const Table information_type;
extern const Table disaster_category;
extern const Table notification_on_disaster_prevention;
extern const Table epicenter_and_hypocenter;
extern const Table eew_forecast_region;
extern const Table seismic_intensity_lower_limit;
extern const Table seismic_intensity_upper_limit;
extern const Table long_period_ground_motion_lower_limit;
extern const Table long_period_ground_motion_upper_limit;
extern const Table seismic_intensity;
extern const Table prefecture;
extern const Table information_serial_code;
extern const Table tsunami_warning_code;
extern const Table tsunami_height;
extern const Table tsunami_forecast_region;
extern const Table volcanic_warning_code;
extern const Table volcano_name;
extern const Table local_government;
extern const Table ash_fall_warning_type;
extern const Table ash_fall_warning_code;
extern const Table expected_ash_fall_time;
extern const Table weather_warning_state;
extern const Table weather_related_disaster_sub_category;
extern const Table weather_forecast_region;
extern const Table flood_warning_level;
extern const Table flood_forecast_region;
extern const Table marine_warning_code;
extern const Table marine_forecast_region;
extern const Table typhoon_reference_time_type;
extern const Table typhoon_scale_category;
extern const Table typhoon_intensity_category;
extern const Table tsunamigenic_potential_en;
extern const Table northwest_pacific_tsunami_height_en;
extern const Table coastal_region_en;
extern const Table a2_country_region_name;
extern const Table a4_hazard_type;
extern const Table a11_japanese_library_ja;
extern const Table a11_international_library_a;
extern const Table a11_international_library_b;
extern const Table ex1_target_area_code_ja;

} // namespace tbl
