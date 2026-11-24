SET(SOURCES screens/ui_Home.c
    screens/ui_Environment.c
    screens/ui_Heartrate.c
    screens/ui_Setting.c
    screens/ui_Timer.c
    screens/ui_Calendar.c
    screens/ui_Bluetooth.c
    screens/ui_Compass.c
    screens/ui_Config.c
    screens/ui_Info.c
    ui.c
    components/ui_comp_hook.c
    ui_helpers.c
    ui_events.c
    images/ui_img_temperature_png.c
    images/ui_img_humidity_png.c
    images/ui_img_heartrate_png.c
    images/ui_img_heartbeat_png.c
    images/ui_img_bluetooth_png.c
    images/ui_img_stopwatch_png.c
    images/ui_img_calendar_png.c
    images/ui_img_environment_png.c
    images/ui_img_health_png.c
    images/ui_img_compass_png.c
    images/ui_img_setting_png.c
    images/ui_img_information_png.c
    images/ui_img_flag_png.c
    images/ui_img_start_png.c
    images/ui_img_restart_png.c
    images/ui_img_pause_png.c
    images/ui_img_face_png.c
    images/ui_img_pointer_png.c
    fonts/ui_font_Cn12.c
    fonts/ui_font_Cn16.c
    fonts/ui_font_Cn32.c
    fonts/ui_font_Cn48.c)

add_library(ui ${SOURCES})
