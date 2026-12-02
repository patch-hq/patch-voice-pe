idf_component_register(
    SRCS
        "patch_control_frames.c"
        "patch_device_state.c"
        "patch_ring_fsm.c"
        "patch_led_table.c"
        "patch_led_diff.c"
        "patch_setup.c"
        "patch_mic_pump_state.c"
        "patch_tts_render.c"
        "patch_audio_events.c"
        "patch_followup.c"
        "patch_timers.c"
    INCLUDE_DIRS
        "include"
    REQUIRES
        # Pure C — no IDF deps.
)
