package com.tengen.gbaemu

import java.io.File
import java.nio.file.Files
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class LayoutStoreTest {
    @Test
    fun gameBoyLayoutsAreTheirOwnAndAnOldFileStillReads() {
        // what 1.0.0 wrote: only the GBA layouts
        val old = "{\n  \"upright\": [\n    {\"id\": \"a\", \"x\": 2500, \"y\": 9000, \"scale\": 15000}\n  ],\n  \"sideways\": []\n}\n"
        val read = LayoutStore.fromJson(old)
        assertEquals(mapOf(LayoutItem.A to Place(0.25f, 0.9f, 1.5f)), read.of(false))
        assertTrue(read.of(false, "gb").isEmpty() && read.of(true, "gb").isEmpty())
        assertEquals(old, LayoutStore.toJson(read)) // untouched until a Game Boy layout is edited
        val edited = read.with(true, mapOf(LayoutItem.B to Place(0.5f, 0.5f, 1f)), "gb")
        assertEquals(read.of(false), edited.of(false)) // the GBA layouts did not move
        assertTrue(edited.of(true).isEmpty())
        assertEquals(mapOf(LayoutItem.B to Place(0.5f, 0.5f, 1f)), edited.of(true, "gb"))
        assertEquals(edited, LayoutStore.fromJson(LayoutStore.toJson(edited)))
        val gba = edited.with(false, emptyMap())
        assertEquals(edited.of(true, "gb"), gba.of(true, "gb")) // and the other way round
    }

    @Test
    fun noFileMeansTheDefaults() {
        val dir = Files.createTempDirectory("layout").toFile()
        assertEquals(LayoutStore.Layouts(), LayoutStore(dir).load())
        dir.deleteRecursively()
    }

    @Test
    fun bothLayoutsAreSavedAndReadBack() {
        val dir = Files.createTempDirectory("layout").toFile()
        val store = LayoutStore(dir)
        val saved = LayoutStore.Layouts(
            upright = mapOf(LayoutItem.A to Place(0.25f, 0.9f, 1.5f), LayoutItem.PICTURE to Place(0.5f, 0.2f, 0.75f)),
            sideways = mapOf(LayoutItem.DPAD to Place(0.1f, 0.6f, 0.5f)),
        )
        assertTrue(store.save(saved))
        assertEquals(saved, LayoutStore(dir).load())
        dir.deleteRecursively()
    }

    @Test
    fun valuesOutOfRangeAreBroughtIn() {
        val dir = Files.createTempDirectory("layout").toFile()
        File(dir, "layout.json").writeText(
            "{\"upright\": [{\"id\": \"a\", \"x\": 15000, \"y\": -20, \"scale\": 90000}, {\"id\": \"nothing\", \"x\": 1, \"y\": 1, \"scale\": 1}], \"sideways\": []}")
        val l = LayoutStore(dir).load()
        assertEquals(mapOf(LayoutItem.A to Place(1f, 0f, 2f)), l.upright) // an unknown item is left out
        assertEquals(emptyMap<LayoutItem, Place>(), l.sideways)
        dir.deleteRecursively()
    }

    @Test
    fun aDamagedFileIsKeptAsBadAndTheDefaultsAreUsed() {
        val dir = Files.createTempDirectory("layout").toFile()
        File(dir, "layout.json").writeText("{\"upright\": [{\"id\": ")
        val store = LayoutStore(dir)
        assertEquals(LayoutStore.Layouts(), store.load())
        assertTrue(store.wasDamaged)
        assertTrue(File(dir, "layout.json.bad").isFile)
        assertFalse(File(dir, "layout.json").exists())
        dir.deleteRecursively()
    }

    @Test
    fun turboEditsRoundTrip() {
        val l = LayoutStore.Layouts().with(false, mapOf(LayoutItem.TURBO_A to Place(0.8f, 0.6f, 1.25f)))
            .with(true, mapOf(LayoutItem.TURBO_B to Place(0.9f, 0.4f, 0.5f)), "gb")
        val json = LayoutStore.toJson(l)
        assertTrue(json.contains("\"turbo_a\"") && json.contains("\"turbo_b\""))
        assertEquals(l, LayoutStore.fromJson(json))
    }

    /** Review focus 1: a layout file as 1.4.0 writes it (GBA and Game Boy edits) reads and writes back unchanged. */
    @Test
    fun aLayoutFileFrom140ReadsAndWritesUnchanged() {
        val v140 = "{\n  \"upright\": [\n    {\"id\": \"a\", \"x\": 2500, \"y\": 9000, \"scale\": 15000}\n  ],\n" +
            "  \"sideways\": [],\n  \"gb_upright\": [],\n  \"gb_sideways\": [\n    {\"id\": \"b\", \"x\": 5000, \"y\": 5000, \"scale\": 10000}\n  ]\n}\n"
        val read = LayoutStore.fromJson(v140)
        assertTrue(read.of(false, "nes").isEmpty() && read.of(true, "nes").isEmpty())
        assertEquals(v140, LayoutStore.toJson(read))
    }

    @Test
    fun nesLayoutsAreTheirOwn() {
        val base = LayoutStore.Layouts(upright = mapOf(LayoutItem.A to Place(0.25f, 0.9f, 1.5f)),
            gbSideways = mapOf(LayoutItem.B to Place(0.5f, 0.5f, 1f)))
        val nes = base.with(false, mapOf(LayoutItem.START to Place(0.75f, 0.85f, 1.25f)), "nes")
        assertEquals(base.of(false), nes.of(false)) // GBA unchanged
        assertEquals(base.of(true, "gb"), nes.of(true, "gb")) // Game Boy unchanged
        assertEquals(mapOf(LayoutItem.START to Place(0.75f, 0.85f, 1.25f)), nes.of(false, "nes"))
        assertTrue(nes.of(true, "nes").isEmpty())
        val json = LayoutStore.toJson(nes)
        assertTrue(json, "\"nes_upright\"" in json && "\"nes_sideways\"" in json)
        assertEquals(nes, LayoutStore.fromJson(json))
        assertFalse("\"nes_upright\"" in LayoutStore.toJson(base)) // written only once edited
    }

    /** Review focus 1: a layout file as 1.5.0 writes it (GBA, Game Boy and NES edits) reads and writes back unchanged. */
    @Test
    fun aLayoutFileFrom150ReadsAndWritesUnchanged() {
        val v150 = "{\n  \"upright\": [\n    {\"id\": \"a\", \"x\": 2500, \"y\": 9000, \"scale\": 15000}\n  ],\n" +
            "  \"sideways\": [],\n  \"gb_upright\": [],\n  \"gb_sideways\": [\n    {\"id\": \"b\", \"x\": 5000, \"y\": 5000, \"scale\": 10000}\n  ],\n" +
            "  \"nes_upright\": [\n    {\"id\": \"start\", \"x\": 7500, \"y\": 8500, \"scale\": 12500}\n  ],\n  \"nes_sideways\": []\n}\n"
        val read = LayoutStore.fromJson(v150)
        for (f in listOf("sms", "gg")) assertTrue(f, read.of(false, f).isEmpty() && read.of(true, f).isEmpty())
        assertEquals(v150, LayoutStore.toJson(read))
    }

    /** 21d, review focus 1: a layout file as 1.6.x writes it (all five families edited) reads and writes back unchanged. */
    @Test
    fun aLayoutFileFrom16xReadsAndWritesUnchanged() {
        fun one(id: String, x: Int) = "[\n    {\"id\": \"$id\", \"x\": $x, \"y\": 9000, \"scale\": 15000}\n  ]"
        val v16 = "{\n  \"upright\": ${one("a", 2500)},\n  \"sideways\": ${one("turbo_b", 5000)},\n" +
            "  \"gb_upright\": [],\n  \"gb_sideways\": ${one("b", 5000)},\n" +
            "  \"nes_upright\": ${one("start", 7500)},\n  \"nes_sideways\": [],\n" +
            "  \"sms_upright\": ${one("a", 1250)},\n  \"sms_sideways\": [],\n" +
            "  \"gg_upright\": [],\n  \"gg_sideways\": ${one("dpad", 2500)}\n}\n"
        val read = LayoutStore.fromJson(v16)
        assertTrue(read.of(false, "snes").isEmpty() && read.of(true, "snes").isEmpty())
        assertEquals(v16, LayoutStore.toJson(read))
    }

    @Test
    fun theSnesLayoutIsItsOwn() {
        val places = mapOf(LayoutItem.X to Place(0.75f, 0.625f, 1.25f), LayoutItem.TURBO_Y to Place(0.5f, 0.5f, 0.5f))
        var base = LayoutStore.Layouts()
        for (f in listOf("gba", "gb", "nes", "sms", "gg")) base = base.with(false, mapOf(LayoutItem.A to Place(0.25f, 0.75f)), f)
        val snes = base.with(false, places, "snes").with(true, mapOf(LayoutItem.Y to Place(0.125f, 0.5f)), "snes")
        for (f in listOf("gba", "gb", "nes", "sms", "gg")) for (side in listOf(false, true)) assertEquals("$f $side", base.of(side, f), snes.of(side, f))
        assertEquals(places, snes.of(false, "snes"))
        assertEquals(mapOf(LayoutItem.Y to Place(0.125f, 0.5f)), snes.of(true, "snes"))
        val json = LayoutStore.toJson(snes)
        assertTrue(json, "\"snes_upright\"" in json && "\"snes_sideways\"" in json && "\"turbo_y\"" in json)
        assertEquals(snes, LayoutStore.fromJson(json))
        assertFalse("snes" in LayoutStore.toJson(base)) // written only once edited
    }

    @Test
    fun segaLayoutsAreTheirOwn() {
        val base = LayoutStore.Layouts(upright = mapOf(LayoutItem.A to Place(0.25f, 0.9f, 1.5f)),
            gbSideways = mapOf(LayoutItem.B to Place(0.5f, 0.5f, 1f)), nesUpright = mapOf(LayoutItem.START to Place(0.75f, 0.85f, 1.25f)))
        val sms = base.with(false, mapOf(LayoutItem.A to Place(0.8f, 0.7f, 1.1f)), "sms")
        val both = sms.with(true, mapOf(LayoutItem.B to Place(0.2f, 0.6f, 0.9f)), "gg")
        for (f in listOf("gba", "gb", "nes")) for (side in listOf(false, true)) assertEquals("$f $side", base.of(side, f), both.of(side, f))
        assertEquals(mapOf(LayoutItem.A to Place(0.8f, 0.7f, 1.1f)), both.of(false, "sms"))
        assertTrue(both.of(true, "sms").isEmpty() && both.of(false, "gg").isEmpty())
        assertEquals(mapOf(LayoutItem.B to Place(0.2f, 0.6f, 0.9f)), both.of(true, "gg"))
        val json = LayoutStore.toJson(both)
        assertTrue(json, "\"sms_upright\"" in json && "\"gg_sideways\"" in json)
        assertEquals(both, LayoutStore.fromJson(json))
        assertFalse("\"sms_upright\"" in LayoutStore.toJson(base)) // written only once edited
        assertFalse("\"gg_upright\"" in LayoutStore.toJson(sms))
    }
}
