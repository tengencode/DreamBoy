package com.tengen.gbaemu

import java.io.File

/**
 * The edited touch layouts in `files/layout.json`: `{"upright": [...], "sideways": [...]}` for GBA games and, once
 * edited, `"gb_upright"` / `"gb_sideways"` for Game Boy and Game Boy Color games and `"nes_upright"` / `"nes_sideways"`
 * for NES games (their own layouts: another picture shape, no L and R), `"sms_upright"` / `"sms_sideways"` for Master
 * System and SG-1000 games and `"gg_upright"` / `"gg_sideways"` for Game Gear games (no Select either), and
 * `"snes_upright"` / `"snes_sideways"` for SNES games (X and Y too), each item
 * `{"id": "a", "x": 2500, "y": 9000, "scale": 15000}` in ten-thousandths ([Json] reads whole numbers). Items not
 * stored are where the default layout puts them. Written safely (a temporary file, then swapped).
 */
class LayoutStore(filesDir: File) {
    data class Layouts(val upright: Map<LayoutItem, Place> = emptyMap(), val sideways: Map<LayoutItem, Place> = emptyMap(),
                       val gbUpright: Map<LayoutItem, Place> = emptyMap(), val gbSideways: Map<LayoutItem, Place> = emptyMap(),
                       val nesUpright: Map<LayoutItem, Place> = emptyMap(), val nesSideways: Map<LayoutItem, Place> = emptyMap(),
                       val smsUpright: Map<LayoutItem, Place> = emptyMap(), val smsSideways: Map<LayoutItem, Place> = emptyMap(),
                       val ggUpright: Map<LayoutItem, Place> = emptyMap(), val ggSideways: Map<LayoutItem, Place> = emptyMap(),
                       val snesUpright: Map<LayoutItem, Place> = emptyMap(), val snesSideways: Map<LayoutItem, Place> = emptyMap()) {
        /** The edits for a direction and a console family (Console.family: "gba", "gb", "nes", "sms", "gg" or "snes"). */
        fun of(sideways: Boolean, family: String = "gba") = when (family) {
            "gb" -> if (sideways) gbSideways else gbUpright
            "nes" -> if (sideways) nesSideways else nesUpright
            "sms" -> if (sideways) smsSideways else smsUpright
            "gg" -> if (sideways) ggSideways else ggUpright
            "snes" -> if (sideways) snesSideways else snesUpright
            else -> if (sideways) this.sideways else upright
        }

        fun with(sideways: Boolean, edits: Map<LayoutItem, Place>, family: String = "gba") = when (family) {
            "gb" -> if (sideways) copy(gbSideways = edits) else copy(gbUpright = edits)
            "nes" -> if (sideways) copy(nesSideways = edits) else copy(nesUpright = edits)
            "sms" -> if (sideways) copy(smsSideways = edits) else copy(smsUpright = edits)
            "gg" -> if (sideways) copy(ggSideways = edits) else copy(ggUpright = edits)
            "snes" -> if (sideways) copy(snesSideways = edits) else copy(snesUpright = edits)
            else -> if (sideways) copy(sideways = edits) else copy(upright = edits)
        }
    }

    private val file = File(filesDir, "layout.json")

    /** True after a [load] that found the file damaged (it is then kept as `layout.json.bad`). */
    var wasDamaged = false
        private set

    fun load(): Layouts {
        wasDamaged = false
        if (!file.isFile) return Layouts()
        return try {
            fromJson(file.readText())
        } catch (e: Exception) {
            file.renameTo(File(file.path + ".bad"))
            wasDamaged = true
            Layouts()
        }
    }

    fun save(layouts: Layouts): Boolean = file.writeSafely(toJson(layouts).toByteArray())

    companion object {
        private const val ONE = 10000f

        fun toJson(l: Layouts): String {
            fun list(edits: Map<LayoutItem, Place>) = edits.entries.sortedBy { it.key.ordinal }.joinToString(",\n", "[\n", "\n  ]") { (item, p) ->
                "    {\"id\": ${Json.str(item.id)}, \"x\": ${(p.x * ONE).toInt()}, \"y\": ${(p.y * ONE).toInt()}, \"scale\": ${(p.scale * ONE).toInt()}}"
            }.replace("[\n\n  ]", "[]")
            // the other families' layouts only once there are any: the file of someone who never edits them stays as it was
            fun family(name: String, upright: Map<LayoutItem, Place>, sideways: Map<LayoutItem, Place>) =
                if (upright.isEmpty() && sideways.isEmpty()) ""
                else ",\n  \"${name}_upright\": ${list(upright)},\n  \"${name}_sideways\": ${list(sideways)}"
            val more = family("gb", l.gbUpright, l.gbSideways) + family("nes", l.nesUpright, l.nesSideways) +
                family("sms", l.smsUpright, l.smsSideways) + family("gg", l.ggUpright, l.ggSideways) +
                family("snes", l.snesUpright, l.snesSideways)
            return "{\n  \"upright\": ${list(l.upright)},\n  \"sideways\": ${list(l.sideways)}$more\n}\n"
        }

        /** Reads what [toJson] writes; values out of range are brought in, unknown items left out; throws on bad JSON. */
        fun fromJson(json: String): Layouts = Json.Reader(json).run {
            var upright = emptyMap<LayoutItem, Place>()
            var sideways = emptyMap<LayoutItem, Place>()
            var gbUpright = emptyMap<LayoutItem, Place>()
            var gbSideways = emptyMap<LayoutItem, Place>()
            var nesUpright = emptyMap<LayoutItem, Place>()
            var nesSideways = emptyMap<LayoutItem, Place>()
            var smsUpright = emptyMap<LayoutItem, Place>()
            var smsSideways = emptyMap<LayoutItem, Place>()
            var ggUpright = emptyMap<LayoutItem, Place>()
            var ggSideways = emptyMap<LayoutItem, Place>()
            var snesUpright = emptyMap<LayoutItem, Place>()
            var snesSideways = emptyMap<LayoutItem, Place>()
            obj { key ->
                val edits = LinkedHashMap<LayoutItem, Place>()
                list {
                    var id = ""
                    var x = 0L
                    var y = 0L
                    var scale = ONE.toLong()
                    obj { field ->
                        when (field) {
                            "id" -> id = string()
                            "x" -> x = number()
                            "y" -> y = number()
                            "scale" -> scale = number()
                            else -> error("unknown key $field")
                        }
                    }
                    LayoutItem.byId(id)?.let {
                        edits[it] = Place((x / ONE).coerceIn(0f, 1f), (y / ONE).coerceIn(0f, 1f),
                            TouchLayout.clampScale(scale / ONE))
                    }
                }
                when (key) {
                    "upright" -> upright = edits
                    "sideways" -> sideways = edits
                    "gb_upright" -> gbUpright = edits
                    "gb_sideways" -> gbSideways = edits
                    "nes_upright" -> nesUpright = edits
                    "nes_sideways" -> nesSideways = edits
                    "sms_upright" -> smsUpright = edits
                    "sms_sideways" -> smsSideways = edits
                    "gg_upright" -> ggUpright = edits
                    "gg_sideways" -> ggSideways = edits
                    "snes_upright" -> snesUpright = edits
                    "snes_sideways" -> snesSideways = edits
                    else -> error("unknown key $key")
                }
            }
            end()
            Layouts(upright, sideways, gbUpright, gbSideways, nesUpright, nesSideways, smsUpright, smsSideways, ggUpright, ggSideways,
                snesUpright, snesSideways)
        }
    }
}
