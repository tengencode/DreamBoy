package com.tengen.gbaemu

/**
 * Each game's own settings (Game settings… in its hold menu), by game id in an [IntStore] (the "game_settings"
 * preferences): a GBA game's save type and clock, [AUTO] = what the app detects, a grey Game Boy game's look
 * ([Looks.SAME] = the one in Settings) and an NES, Master System or SNES game's TV system (19b, 20b, 21d). Also what was detected the last time the game
 * ran without overrides, to show beside Auto.
 */
class GameSettings(private val store: IntStore) {
    data class Game(val saveType: Int = AUTO, val clock: Int = AUTO, val look: Int = Looks.SAME, val tv: Int = AUTO) {
        /** Nothing is forced on the cartridge: what the app detects is what runs. */
        val detects: Boolean get() = saveType == AUTO && clock == AUTO
    }

    fun of(id: String): Game = Game(
        store.get("$id.save")?.takeIf { it in SAVE_CHOICES } ?: AUTO,
        store.get("$id.clock")?.takeIf { it == CLOCK_OFF || it == CLOCK_ON } ?: AUTO,
        store.get("$id.look")?.takeIf(Looks::valid) ?: Looks.SAME,
        store.get("$id.tv")?.takeIf(::validTv) ?: AUTO,
    )

    fun set(id: String, game: Game) {
        store.put("$id.save", game.saveType.takeIf { it != AUTO })
        store.put("$id.clock", game.clock.takeIf { it != AUTO })
        store.put("$id.look", game.look.takeIf(Looks::valid))
        store.put("$id.tv", game.tv.takeIf(::validTv))
    }

    /** The detected save type and whether a clock was found, or null if the game has not run yet. */
    fun detected(id: String): Pair<Int, Boolean>? {
        val save = store.get("$id.detected_save") ?: return null
        return save to (store.get("$id.detected_clock") == 1)
    }

    /** After a game opened without overrides: what the app found ([hardware] = NativeBridge.HW_* bits). */
    fun remember(id: String, saveType: Int, hardware: Int) {
        store.put("$id.detected_save", saveType)
        store.put("$id.detected_clock", if (hardware and NativeBridge.HW_RTC != 0) 1 else 0)
    }

    /** After an NES, Master System or SNES game opened with its TV system on Auto: what Auto chose (NativeBridge.tvSystem;
     * other values, such as a Game Gear game's -1, are not kept). */
    fun rememberTv(id: String, tv: Int) {
        if (validTv(tv)) store.put("$id.detected_tv", tv)
    }

    /** What Auto chose the last time the game opened on Auto, or null. */
    fun detectedTv(id: String): Int? = store.get("$id.detected_tv")?.takeIf(::validTv)

    companion object {
        const val AUTO = -1
        const val TV_NTSC = 0 // the numbers of nes_timing_t (core_nes/include/nes.h), sms_tv_t (core_sms/include/sms.h) and snes_tv_t (core_snes/include/snes.h)
        const val TV_PAL = 1

        private fun validTv(tv: Int) = tv == TV_NTSC || tv == TV_PAL

        /** A TV system's word in Game settings: short, as three sit side by side. */
        fun tvName(tv: Int): String = when (tv) {
            TV_NTSC -> "60 Hz"
            TV_PAL -> "50 Hz"
            else -> "Auto"
        }

        /** The TV system's help: what each means, and what Auto chose the last time when that is known ([detected]). */
        fun tvHelp(detected: Int?): String {
            val chose = when (detected) {
                TV_NTSC -> " Auto chose 60 Hz the last time."
                TV_PAL -> " Auto chose 50 Hz the last time."
                else -> ""
            }
            return "60 Hz for US and Japanese games, 50 Hz for European ones.$chose Used the next time this game opens. " +
                "Save states made with the other setting don't load."
        }

        /** What an SNES game's IPS patch was made for (Patch.MADE_*), in Game settings. */
        fun madeName(made: Int): String = when (made) {
            Patch.MADE_BARE -> "A file without a header"
            Patch.MADE_HEADERED -> "A file with a header"
            else -> "Auto"
        }

        /** Its help: what Auto chose ([auto], null = not known), and what the other choice does. */
        fun madeHelp(auto: Int?): String =
            (auto?.let { "Auto chose ${madeName(it).replaceFirstChar(Char::lowercase)}. " } ?: "") +
                "If the game looks broken, pick the other kind. The two are separate games, each with its own save."

        const val SAVE_NONE = 0 // the numbers of gba_save_type_t (core/include/gba.h)
        const val SAVE_UNKNOWN = 1
        const val SAVE_SRAM = 2
        const val SAVE_FLASH64 = 3
        const val SAVE_FLASH128 = 4
        const val SAVE_EEPROM = 5
        const val SAVE_EEPROM512 = 6
        const val SAVE_EEPROM8K = 7
        const val CLOCK_OFF = 0
        const val CLOCK_ON = 1

        /** The save types the user can pick (not "unknown" or "EEPROM, size not known"). */
        val SAVE_CHOICES = listOf(SAVE_NONE, SAVE_SRAM, SAVE_FLASH64, SAVE_FLASH128, SAVE_EEPROM512, SAVE_EEPROM8K)

        fun saveName(type: Int): String = when (type) {
            SAVE_NONE -> "None"
            SAVE_UNKNOWN -> "Not known yet"
            SAVE_SRAM -> "SRAM"
            SAVE_FLASH64 -> "Flash 64K"
            SAVE_FLASH128 -> "Flash 128K"
            SAVE_EEPROM -> "EEPROM"
            SAVE_EEPROM512 -> "EEPROM 512 B"
            SAVE_EEPROM8K -> "EEPROM 8K"
            else -> "Auto"
        }
    }
}
