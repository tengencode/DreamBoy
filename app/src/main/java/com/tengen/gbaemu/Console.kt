package com.tengen.gbaemu

/** Why a game did not open, in the player's words ([code]: what NativeBridge.loadGame returned, not 0). */
fun loadErrorText(code: Int): String =
    if (code == NativeBridge.ERR_UNSUPPORTED) "This cartridge type isn't supported yet." else NOT_A_GAME

const val NOT_A_GAME = "Not a game this app can play."
const val NOT_A_PATCH = "That file isn't a patch."

/** Why a patch was refused ([Patch.Refused]), in the player's words. */
fun patchRefusedText(reason: Patch.Reason): String = when (reason) {
    Patch.Reason.DAMAGED -> "This patch file is damaged."
    Patch.Reason.WRONG_GAME -> "This patch is for another version of the game."
    Patch.Reason.TOO_BIG -> "The patched game would be over 32 MB."
}


/**
 * Which console a game is for. [native] is the number the C side uses (NativeBridge.CONSOLE_*); [frameWidth] x
 * [frameHeight] its picture; [hasShoulders]: it has L and R buttons; [mark] is printed on the game's label.
 */
enum class Console(val native: Int, val frameWidth: Int, val frameHeight: Int, val hasShoulders: Boolean, val mark: String) {
    GBA(0, 240, 160, true, "GBA"),
    GB(1, 160, 144, false, "GB"),
    GBC(2, 160, 144, false, "GBC"),
    NES(3, 256, 224, false, "NES"),
    SMS(4, 256, 192, false, "SMS"),
    GG(5, 160, 144, false, "GG"),
    SG(6, 256, 192, false, "SG-1000"),
    SNES(7, 256, 224, true, "SNES");

    /** RetroAchievements' number for the console (rcheevos' rc_consoles.h). */
    val raId: Int get() = when (this) {
        GBA -> 5
        GB -> 4
        GBC -> 6
        NES -> 7
        SMS -> 11
        GG -> 15
        SG -> 33
        SNES -> 3
    }

    /** The cheat types' names by number (17c): each core has its own (gba_cheat_type_t, gb_cheat_type_t,
     * nes_cheat_type_t, sms_cheat_type_t, snes_cheat_type_t); 0 is Auto. */
    val cheatTypes: List<String> get() = when (this) {
        GBA -> CHEAT_TYPES
        GB, GBC -> GB_CHEAT_TYPES
        NES -> NES_CHEAT_TYPES
        SMS, GG, SG -> SMS_CHEAT_TYPES
        SNES -> SNES_CHEAT_TYPES
    }

    /** The kinds of cheat codes the console's games take, as the empty cheat list names them. */
    val cheatKinds: String get() = when (this) {
        GBA -> "Action Replay, GameShark or CodeBreaker"
        GB, GBC -> "Game Genie or GameShark"
        NES -> "Game Genie or raw" // "No cheats yet. Add Game Genie or raw codes."
        SMS, GG, SG, SNES -> "Pro Action Replay, Game Genie or raw"
    }

    /** Game Boy and Game Boy Color games share their buttons and layouts: one family; so do Master System and SG-1000
     *  games (a 4:3 picture); GBA, NES, Game Gear and SNES are the others. */
    val family: String get() = when (this) {
        GBA -> "gba"
        GB, GBC -> "gb"
        NES -> "nes"
        SMS, SG -> "sms"
        GG -> "gg"
        SNES -> "snes"
    }

    /** The [family]'s name on screen (the layout editor). */
    val familyName: String get() = when (this) {
        GBA -> "GBA"
        GB, GBC -> "Game Boy"
        NES -> "NES"
        SMS, SG -> "Master System"
        GG -> "Game Gear"
        SNES -> "SNES"
    }

    val sega: Boolean get() = this == SMS || this == GG || this == SG

    /** Whether the console has a Select button (the Sega consoles have none: their touch layouts leave it out). */
    val hasSelect: Boolean get() = !sega

    /** Whether the console has X and Y buttons. */
    val hasXY: Boolean get() = this == SNES

    /** The labels of the A and B items (touch buttons, turbo buttons, the layout editor): the Sega consoles' 2 and 1. */
    val buttonLabels: Pair<String, String> get() = if (sega) "2" to "1" else "A" to "B"

    companion object {
        /** Every family's name, in the order the settings show them. */
        val FAMILIES = listOf("gba", "gb", "nes", "sms", "gg", "snes")

        /** A family's console (its first: GB for "gb"); GBA for a name not in [FAMILIES]. */
        fun ofFamily(family: String): Console = entries.firstOrNull { it.family == family } ?: GBA

        fun ofNative(n: Int): Console? = entries.firstOrNull { it.native == n }

        /** By the file name's ending alone (`.gba`, `.gb`, `.gbc`, `.nes`, `.sms`, `.gg`, `.sg`, `.sfc`, `.smc`, any
         *  case); null for anything else. */
        fun ofName(fileName: String): Console? = when {
            fileName.endsWith(".gba", ignoreCase = true) -> GBA
            fileName.endsWith(".gbc", ignoreCase = true) -> GBC
            fileName.endsWith(".gb", ignoreCase = true) -> GB
            fileName.endsWith(".nes", ignoreCase = true) -> NES
            fileName.endsWith(".sms", ignoreCase = true) -> SMS
            fileName.endsWith(".gg", ignoreCase = true) -> GG
            fileName.endsWith(".sg", ignoreCase = true) -> SG
            fileName.endsWith(".sfc", ignoreCase = true) || fileName.endsWith(".smc", ignoreCase = true) -> SNES
            else -> null
        }

        /**
         * The same rule as the C side's machine_detect. By content first: the NES file's "NES\x1A" at its start
         * (unless a Game Boy header fits: a Game Boy ROM's first code bytes may spell it), else a Game Boy Advance
         * header (its fixed byte and checksum), else a Game Boy header (its checksum, and a size byte that fits the
         * file; bit 7 of byte 0x143 = Game Boy Color) — for a file named `.sms` / `.gg` / `.sg` / `.sfc` / `.smc` only with the
         * header's logo too (a Sega or SNES file has no magic, and about one in 256 passes the Game Boy header test by chance). Then by
         * [fileName]'s ending — and then the colour bit still tells a Game Boy game from a Game Boy Color one. Then a
         * "TMR SEGA" header at 0x7FF0, 0x3FF0 or 0x1FF0: region 3 or 4 a Master System game, 5-7 a Game Gear one;
         * and last a valid SNES internal header. Null: not a game of these consoles as far as can be told.
         */
        fun of(rom: ByteArray, fileName: String?): Console? {
            val named = fileName?.let(::ofName)
            val needsLogo = named?.sega == true || named == SNES
            if (nesMagic(rom) && !gbHeader(rom)) return NES
            if (gbaHeader(rom) && (!needsLogo || hasLogo(rom, 0x04, GBA_LOGO))) return GBA
            val color = rom.size > 0x143 && rom[0x143].toInt() and 0x80 != 0
            if (gbHeader(rom) && (!needsLogo || hasLogo(rom, 0x104, GB_LOGO))) return if (color) GBC else GB
            return when (named) {
                GB, GBC -> if (color) GBC else GB
                null -> segaHeader(rom) ?: if (snesHeader(rom)) SNES else null
                else -> named
            }
        }

        private val GBA_LOGO = byteArrayOf(0x24, 0xFF.toByte(), 0xAE.toByte(), 0x51, 0x69, 0x9A.toByte(), 0xA2.toByte(), 0x21)
        private val GB_LOGO = byteArrayOf(0xCE.toByte(), 0xED.toByte(), 0x66, 0x66, 0xCC.toByte(), 0x0D, 0x00, 0x0B)

        private fun hasLogo(rom: ByteArray, at: Int, logo: ByteArray) =
            rom.size >= at + logo.size && logo.indices.all { rom[at + it] == logo[it] }

        private fun segaHeader(rom: ByteArray): Console? {
            for (at in intArrayOf(0x7FF0, 0x3FF0, 0x1FF0)) {
                if (rom.size < at + 16 || !hasLogo(rom, at, "TMR SEGA".toByteArray())) continue
                return when (rom[at + 15].toInt() shr 4 and 0xF) {
                    3, 4 -> SMS
                    5, 6, 7 -> GG
                    else -> null
                }
            }
            return null
        }

        /** Where an SNES internal header can be, and the map modes (its byte 0x15's low digit) that fit each place. */
        private val SNES_PLACES = listOf(0x7FC0 to setOf(0, 2, 3), 0xFFC0 to setOf(1), 0x40FFC0 to setOf(5), 0x407FC0 to setOf(0, 2))
        /** What a game's first instruction often is. */
        private val SNES_FIRST_OPS = setOf(0x78, 0x18, 0x5C, 0xC2, 0xE2, 0x4C, 0x9C, 0xA9, 0x20, 0x22, 0x4B, 0x8B)

        /** The same rule as core_snes' snes_header_valid: the likeliest of the four places has a checksum that fits its
         *  complement and a map mode that fits the place. A 512-byte copier header is skipped. */
        private fun snesHeader(rom: ByteArray): Boolean {
            val skip = if (rom.size % 0x2000 == 512) 512 else 0
            val size = rom.size - skip
            if (size !in 0x8000..(8 shl 20)) return false
            fun byte(at: Int) = rom[skip + at].toInt() and 0xFF
            fun word(at: Int) = byte(at) or (byte(at + 1) shl 8)
            fun pairFits(h: Int) = word(h + 0x1C) xor word(h + 0x1E) == 0xFFFF
            fun mapFits(h: Int, maps: Set<Int>) = byte(h + 0x15) and 0xF in maps
            fun score(h: Int, maps: Set<Int>): Int {
                val reset = word(h + 0x3C)
                val first = (h and 0x7FFF.inv()) + reset - 0x8000
                var score = 0
                if (pairFits(h)) score += 4
                if (mapFits(h, maps)) score += 2
                if (byte(h + 0x17) in 8..13 && 0x400 shl byte(h + 0x17) >= size) score++
                if (reset >= 0x8000) score += if (first < size && byte(first) in SNES_FIRST_OPS) 3 else 2
                if ((0 until 21).all { byte(h + it) == 0 || byte(h + it) in 0x20..0x7E }) score++
                return score
            }
            val (h, maps) = SNES_PLACES.filter { (h, _) -> h + 0x40 <= size }.maxByOrNull { (h, maps) -> score(h, maps) }!!
            return pairFits(h) && mapFits(h, maps)
        }

        fun nesMagic(rom: ByteArray): Boolean =
            rom.size >= 4 && rom[0] == 0x4E.toByte() && rom[1] == 0x45.toByte() && rom[2] == 0x53.toByte() && rom[3] == 0x1A.toByte()

        private fun gbaHeader(rom: ByteArray): Boolean {
            if (rom.size < 0xC0 || rom[0xB2] != 0x96.toByte()) return false
            var sum = 0
            for (i in 0xA0..0xBC) sum -= rom[i]
            return (sum - 0x19).toByte() == rom[0xBD]
        }

        private fun gbHeader(rom: ByteArray): Boolean {
            if (rom.size < 0x150) return false
            val code = rom[0x148].toInt() and 0xFF
            if (code > 8 || 0x8000L shl code != rom.size.toLong()) return false
            var sum = 0
            for (i in 0x134..0x14C) sum = sum - rom[i] - 1
            return sum.toByte() == rom[0x14D]
        }
    }
}
