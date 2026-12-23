package com.voxlab.android

import android.app.Activity
import android.app.Instrumentation
import android.os.Bundle
import org.json.JSONObject
import java.io.File

class LabSmoke : Instrumentation() {
    private var exportFixtures = false

    override fun onCreate(arguments: Bundle?) {
        exportFixtures = arguments?.getString("exportFixtures") == "true"
        super.onCreate(arguments)
        start()
    }

    override fun onStart() {
        val result = Bundle()
        val code = try {
            val context = targetContext
            val schema = context.assets.open("schema.json").bufferedReader().use { Schema(JSONObject(it.readText())) }
            for (engine in engines.keys) {
                val preset = schema.fresh(engine)
                val bypass = render(context, schema, preset)
                check(bypass.dry.size > 44 && bypass.dry.drop(44).any { it != 0.toByte() }) { "$engine produced silence." }
                check(bypass.dry.contentEquals(render(context, schema, preset).dry)) { "$engine changed between identical renders." }
                check(bypass.dry.contentEquals(bypass.wet)) { "$engine changed audio with no effects." }
                for ((name, fields) in schema.effectFields) {
                    val stage = Stage(name, schema.defaults(fields))
                    val active = render(context, schema, preset.copy(stages = listOf(stage)))
                    check(active.dry.size == active.wet.size) { "$name changed frame count." }
                    check(!active.dry.contentEquals(active.wet)) { "$name had no effect." }
                    val disabled = render(context, schema, preset.copy(stages = listOf(stage.copy(enabled = false))))
                    check(disabled.dry.contentEquals(disabled.wet)) { "$name did not bypass." }
                }
                if (exportFixtures) {
                    val stage = Stage("daisy_chorus", schema.defaults(schema.effectFields.getValue("daisy_chorus")))
                    val fixture = preset.copy(name = engine, stages = listOf(stage))
                    val output = render(context, schema, fixture)
                    File(context.cacheDir, "$engine.json").writeText(fixture.json().toString())
                    File(context.cacheDir, "$engine-dry.wav").writeBytes(output.dry)
                    File(context.cacheDir, "$engine-wet.wav").writeBytes(output.wet)
                }
                if (usesRhythm(engine)) {
                    val rhythm = render(context, schema, preset.copy(mode = "rhythm"))
                    check(rhythm.dry.size == 44 + 2 * 32000) { "Unexpected $engine rhythm length." }
                    check(NativeAudio.phones(preset.text.toByteArray(), true).isNotEmpty())
                }
            }
            val preset = schema.fresh().copy(name = "Conductor", stages = schema.effectFields.map { (name, fields) ->
                Stage(name, schema.defaults(fields), name != "daisy_phaser")
            }, phones = mapOf("0" to mapOf("voicing" to 0.8)))
            val serialized = preset.json().toString()
            val restored = schema.parse(JSONObject(serialized))
            check(restored.json().toString() == serialized) { "Preset round trip changed fields." }
            val chained = render(context, schema, restored)
            check(!chained.dry.contentEquals(chained.wet))
            val pitch = restored.copy(stages = listOf(Stage("daisy_pitch_shift",
                schema.defaults(schema.effectFields.getValue("daisy_pitch_shift")) + ("flutter" to 60))))
            check(render(context, schema, pitch).wet.contentEquals(render(context, schema, pitch).wet)) {
                "Pitch shift flutter changed between identical renders."
            }
            val reversed = render(context, schema, restored.copy(stages = restored.stages.reversed()))
            check(!reversed.wet.contentEquals(chained.wet)) { "Stage order did not affect the sound." }
            val unsupported = JSONObject(serialized).put("engine", "espeak")
            check(runCatching { schema.parse(unsupported) }.isFailure)
            result.putString("stream", "\nPassed native renders, eight DaisySP effects, rhythm, bypass and preset round trips.\n")
            Activity.RESULT_OK
        } catch (error: Throwable) {
            result.putString("stream", "\n${error.stackTraceToString()}\n")
            Activity.RESULT_CANCELED
        }
        finish(code, result)
    }
}
