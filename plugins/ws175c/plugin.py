from pokeldn.app import i18n

BOARD = "Waveshare ESP32-S3-Touch-AMOLED-1.75C"


def register(api):
    locale = getattr(i18n, "locale", lambda: "en")().lower()
    traditional = locale in ("zh-tw", "zh-hant") or locale.startswith("zh-hant-")
    api.add_firmware(
        "ws175c", BOARD + ("（觸控版）" if traditional else " (Touch)"), "radio.bin", "ESP32-S3",
        "滑動至副畫面即可啟動獨立配布。"
        if traditional else
        "Swipe to the second page to start distribution.",
    )
    api.add_firmware(
        "ws175c_notouch", BOARD + ("（非觸控版）" if traditional else " (Non-touch)"),
        "radio-notouch.bin", "ESP32-S3",
        "已儲存配布資料時，開機後 3 秒內未收到主機指令即自動配布。"
        if traditional else
        "If a gift is stored and no host command arrives, distribution starts three seconds after power-on.",
    )
