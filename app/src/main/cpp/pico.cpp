#include "pico.hpp"

#include <array>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

extern "C" {
#include "picoapi.h"
}

// Adapted from the pinned esp_picotts.c by DiUS Computing Pty Ltd.
// Copyright (C) 2024 DiUS Computing Pty Ltd. Licensed under Apache-2.0.
// The host uses the same approximation as firmware.
extern "C" double picoos_quick_exp(double y) {
    const auto hi = static_cast<std::int32_t>(1512775.3951951856938297995605697f * y) + 1072632447;
    const auto bits = static_cast<std::uint64_t>(static_cast<std::uint32_t>(hi)) << 32;
    double result;
    std::memcpy(&result, &bits, sizeof(result));
    return result;
}

namespace {

const pico_Char* pico_text(const char* text) {
    return reinterpret_cast<const pico_Char*>(text);
}

void check(pico_Status status, const char* operation) {
    if (status < 0)
        throw std::runtime_error(std::string(operation) + " (Pico status " + std::to_string(status) + ")");
}

struct Pico {
    // The host file loader copies the voice resources into the Pico arena.
    std::vector<std::uint8_t> memory = std::vector<std::uint8_t>(3'000'000);
    pico_System system = nullptr;
    pico_Engine engine = nullptr;

    ~Pico() {
        if (engine) pico_disposeEngine(system, &engine);
        if (system) pico_terminate(&system);
    }

    void open(const std::filesystem::path& resources) {
        check(pico_initialize(memory.data(), memory.size(), &system), "Pico initialization failed");
        check(pico_createVoiceDefinition(system, pico_text("PicoVoice")), "Pico voice creation failed");
        for (const auto* file : {"en-US_ta.bin", "en-US_lh0_sg.bin"}) {
            pico_Resource resource = nullptr;
            const auto path = (resources / file).string();
            check(pico_loadResource(system, pico_text(path.c_str()), &resource), "Pico resource load failed");
            pico_Retstring name{};
            check(pico_getResourceName(system, resource, name), "Pico resource name failed");
            check(pico_addResourceToVoiceDefinition(system, pico_text("PicoVoice"), pico_text(name)),
                  "Pico voice resource registration failed");
        }
        check(pico_newEngine(system, pico_text("PicoVoice"), &engine), "Pico engine creation failed");
    }
};

}  // namespace

voice_experiment::RenderResult render_pico(const std::filesystem::path& resources,
    std::string_view text, speech::SynthesisConfig config, std::span<std::int16_t> output) {
    if (!config.valid() || text.empty() || text.size() > 127 || text.find('<') != text.npos)
        throw std::runtime_error("Pico requires plain text of 1–127 UTF-8 bytes and valid prosody.");

    std::string request(text);
    if (config.pitch_percent != 100 || config.rate_percent != 100 || config.gain_percent != 100) {
        request = "<pitch level=\"" + std::to_string(config.pitch_percent)
                + "\"><speed level=\"" + std::to_string(config.rate_percent)
                + "\"><volume level=\"" + std::to_string(config.gain_percent / 2)
                + "\">" + request + "</volume></speed></pitch><volume level=\"50\">";
    }
    request.push_back('\0');

    Pico pico;
    pico.open(resources);
    std::size_t written = 0;
    for (std::size_t offset = 0; offset < request.size();) {
        pico_Int16 consumed = 0;
        check(pico_putTextUtf8(pico.engine, pico_text(request.data() + offset),
                             request.size() - offset, &consumed), "Pico text submission failed");
        if (consumed <= 0) throw std::runtime_error("Pico did not consume input.");
        offset += consumed;

        pico_Status status;
        do {
            std::array<std::int16_t, 256> chunk;
            pico_Int16 bytes = 0;
            pico_Int16 type = 0;
            status = pico_getData(pico.engine, chunk.data(), sizeof(chunk), &bytes, &type);
            check(status, "Pico synthesis failed");
            if (bytes < 0 || bytes % 2 || (bytes && type != PICO_DATA_PCM_16BIT))
                throw std::runtime_error("Unexpected Pico audio format.");
            const auto frames = static_cast<std::size_t>(bytes) / 2;
            if (frames > output.size() - written) return {};
            std::memcpy(output.data() + written, chunk.data(), bytes);
            written += frames;
        } while (status == PICO_STEP_BUSY);
    }
    return {written != 0, written};
}
