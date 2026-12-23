package com.voxlab.android

import android.content.Context
import org.json.JSONArray
import org.json.JSONObject
import java.io.File
import kotlin.math.abs
import kotlin.math.round

internal val engines = linkedMapOf(
    "pico" to "PicoTTS", "formant" to "Formant", "psola" to "PSOLA", "diphone" to "Diphone",
)

internal val effects = linkedMapOf(
    "daisy_flanger" to "Flanger", "daisy_chorus" to "Chorus",
    "daisy_autowah" to "Autowah", "daisy_decimator" to "Decimator",
    "daisy_overdrive" to "Overdrive", "daisy_pitch_shift" to "Pitch Shift",
    "daisy_phaser" to "Phaser", "daisy_reverb" to "Reverb",
)

internal fun usesRhythm(engine: String) = engine == "formant" || engine == "psola"

internal typealias Controls = Map<String, Any>

internal data class Field(
    val key: String, val label: String, val group: String, val default: Any,
    val min: Double, val max: Double, val step: Double, val integral: Boolean,
)

internal data class Stage(val effect: String, val controls: Controls, val enabled: Boolean = true)

internal data class Preset(
    val name: String, val engine: String, val text: String, val mode: String,
    val controls: Controls, val rhythm: Controls, val phones: Map<String, Controls>,
    val stages: List<Stage>,
) {
    fun json() = JSONObject()
        .put("version", 1).put("name", name).put("engine", engine)
        .put("text", text).put("mode", mode).put("controls", JSONObject(controls))
        .put("rhythm", JSONObject(rhythm)).put("phones", JSONObject(phones.mapValues { JSONObject(it.value) }))
        .put("dsp", JSONArray(stages.map {
            JSONObject().put("effect", it.effect).put("enabled", it.enabled)
                .put("controls", JSONObject(it.controls))
        }))
}

internal class Schema(root: JSONObject) {
    private val modifiers = root.getJSONArray("modifiers").objects()
    val phone = fields(root.getJSONArray("phone"))
    val rhythm = fields(root.getJSONArray("rhythm"))
    val engineFields = mapOf(
        "pico" to fields(root.getJSONArray("pico")),
        "formant" to fields(root.getJSONArray("formant")) + phone,
        "psola" to phone,
        "diphone" to fields(root.getJSONArray("concat")),
    )
    val effectFields = effects.keys.associateWith { fields(root.getJSONObject("dsp").getJSONArray(it)) }
    val formantPresets = root.getJSONObject("panelPresets").let { presets ->
        presets.keys().asSequence().associateWith { name ->
            presets.getJSONObject(name).let { values ->
                values.keys().asSequence().associateWith(values::get)
            }
        }
    }

    private fun fields(array: JSONArray) = array.objects().map {
        val key = it.getString("key")
        Field(key, it.optString("label", readable(key)), it.getString("group"), it.get("default"),
            it.optDouble("min"), it.optDouble("max"), it.optDouble("step", 1.0), it.optBoolean("integral"))
    }

    fun defaults(fields: List<Field>): Controls = fields.associate { it.key to it.default }

    fun fresh(engine: String = "formant", text: String = "The moon is blue."): Preset {
        val fields = defaults(engineFields.getValue(engine))
        val controls = if (engine == "formant") fields + mapOf(
            "pitch_hz" to 120, "enableF4" to true, "overlapMs" to 0,
            "jitterPct" to 0, "shimmerPct" to 0, "breathiness" to 0.047,
        ) else fields
        return Preset("", engine, text, "free", controls, defaults(rhythm), emptyMap(), emptyList())
    }

    fun choices(key: String, engine: String, mode: String): Map<Int, String> = when (key) {
        "beats" -> listOf(1, 2, 4, 8, 12, 16).associateWith(Int::toString)
        "grid_ticks" -> mapOf(1 to "Sixteenth", 2 to "Eighth", 4 to "Quarter")
        "pattern" -> mapOf(0 to "Words", 1 to "Syllables", 2 to "Whole", 3 to "Sparse")
        "modifier" -> modifiers.indices.filter {
            modifiers[it].optBoolean(engine) && (mode != "rhythm" || modifiers[it].optBoolean("rhythm"))
        }.associateWith { modifiers[it].getString("label") }
        else -> emptyMap()
    }

    fun parse(source: JSONObject): Preset {
        require(source.get("version") == 1) { "Expected a version 1 VOX Lab preset." }
        val name = source.get("name") as? String ?: error("Invalid preset name.")
        val text = source.get("text") as? String ?: error("Invalid phrase.")
        require(name.length <= 80 && text.length <= 511 && '\u0000' !in text) { "Invalid name or phrase length." }
        val engine = source.getString("engine").let { if (it == "diphone-original") "diphone" else it }
        val fields = engineFields[engine] ?: error("Unsupported engine: $engine")
        val mode = source.getString("mode")
        require(mode == "free" || mode == "rhythm" && usesRhythm(engine)) { "Unsupported mode for $engine." }
        val controls = validate(source.getJSONObject("controls"), fields, engine, mode)
        val rhythmControls = validate(source.getJSONObject("rhythm"), rhythm, engine, mode)
        val phones = source.getJSONObject("phones")
        require(phones.length() <= 256 && (usesRhythm(engine) || phones.length() == 0)) { "Invalid phoneme overrides." }
        val overrides = phones.keys().asSequence().associateWith { index ->
            require(index.matches(Regex("0|[1-9][0-9]{0,2}"))) { "Invalid phoneme index." }
            validate(phones.getJSONObject(index), phone, engine, mode, complete = false)
        }
        val stages = when (val dsp = source.opt("dsp")) {
            null -> emptyList()
            is JSONObject -> listOf(dsp)
            is JSONArray -> dsp.objects()
            else -> error("Invalid effect chain.")
        }.map { stage ->
            val effect = stage.getString("effect")
            val effectSchema = effectFields[effect] ?: error("Unsupported effect: $effect")
            val enabled = if (stage.has("enabled"))
                stage.get("enabled") as? Boolean ?: error("Invalid effect switch.") else true
            Stage(effect, validate(stage.getJSONObject("controls"), effectSchema, engine, mode), enabled)
        }
        return Preset(name, engine, text, mode, controls, rhythmControls, overrides, stages)
    }

    private fun validate(
        values: JSONObject, fields: List<Field>, engine: String, mode: String, complete: Boolean = true,
    ): Controls {
        require(!complete || values.length() == fields.size) { "Incomplete preset controls." }
        val byKey = fields.associateBy { it.key }
        return values.keys().asSequence().associateWith { key ->
            val field = byKey[key] ?: error("Unsupported control: $key")
            val value = values.get(key)
            if (field.default is Boolean) {
                require(value is Boolean) { "Invalid control: $key" }
            } else {
                val n = (value as? Number)?.toDouble() ?: error("Invalid control: $key")
                val choices = choices(key, engine, mode)
                require(n.isFinite() && n in field.min..field.max &&
                    (!field.integral || abs((n - field.min) / field.step - round((n - field.min) / field.step)) < 1e-8) &&
                    (choices.isEmpty() || n == n.toInt().toDouble() && n.toInt() in choices)) { "Invalid control: $key" }
            }
            value
        }
    }
}

internal fun JSONArray.objects() = List(length(), ::getJSONObject)

private fun readable(key: String) = key
    .replace(Regex("([a-z])([A-Z])"), "$1 $2")
    .replace('_', ' ').replaceFirstChar(Char::uppercase)

internal object NativeAudio {
    init { System.loadLibrary("voxlab") }

    external fun phones(text: ByteArray, rhythm: Boolean): ByteArray
    external fun render(engine: String, mode: String, resources: String, text: ByteArray, controls: Array<String>): ByteArray
    external fun effect(wav: ByteArray, name: String, controls: Array<String>, mix: Double): ByteArray
}

internal data class Rendered(val dry: ByteArray, val wet: ByteArray)

private val renderLock = Any()

internal fun render(context: Context, schema: Schema, preset: Preset): Rendered = synchronized(renderLock) {
    val resources = File(context.filesDir, "pico-en-us-v1").apply { mkdirs() }
    for (name in listOf("en-US_ta.bin", "en-US_lh0_sg.bin")) {
        val output = File(resources, name)
        if (!output.isFile) {
            val temporary = File(resources, "$name.tmp")
            context.assets.open("pico/$name").use { input -> temporary.outputStream().use { input.copyTo(it) } }
            check(temporary.renameTo(output)) { "Could not install Pico voice resources." }
        }
    }
    val controls = buildList {
        fun addControls(values: Controls, prefix: String = "") {
            values.forEach { (key, value) ->
                val argument = if (value is Boolean) (if (value) 1 else 0) else value
                add("$prefix$key=$argument")
            }
        }
        addControls(preset.controls)
        if (preset.mode == "rhythm") addControls(preset.rhythm, "rhythm.")
        preset.phones.forEach { (index, values) -> addControls(values, "phone.$index.") }
    }
    val dry = NativeAudio.render(preset.engine, preset.mode, resources.path, preset.text.toByteArray(), controls.toTypedArray())
    val wet = preset.stages.fold(dry) { audio, stage ->
        if (!stage.enabled) audio else {
            val arguments = schema.effectFields.getValue(stage.effect).filter { it.key != "mix" }
                .map { stage.controls.getValue(it.key).toString() }
            NativeAudio.effect(audio, stage.effect, arguments.toTypedArray(),
                (stage.controls.getValue("mix") as Number).toDouble())
        }
    }
    Rendered(dry, wet)
}
