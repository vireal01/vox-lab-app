#include "native.hpp"

#include <jni.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace {
std::string bytes(JNIEnv* env, jbyteArray array) {
    std::string result(env->GetArrayLength(array), '\0');
    env->GetByteArrayRegion(array, 0, result.size(), reinterpret_cast<jbyte*>(result.data()));
    return result;
}

std::string string(JNIEnv* env, jstring input) {
    const char* text = env->GetStringUTFChars(input, nullptr);
    if (!text) throw std::runtime_error("Unable to read native argument.");
    std::string result(text);
    env->ReleaseStringUTFChars(input, text);
    return result;
}

std::vector<std::string> arguments(JNIEnv* env, jobjectArray array) {
    std::vector<std::string> result;
    for (jsize i = 0, count = env->GetArrayLength(array); i < count; ++i) {
        auto item = static_cast<jstring>(env->GetObjectArrayElement(array, i));
        result.push_back(string(env, item));
        env->DeleteLocalRef(item);
    }
    return result;
}

template<class Work>
jbyteArray result(JNIEnv* env, Work work) {
    try {
        const auto audio = work();
        auto array = env->NewByteArray(audio.size());
        if (array) env->SetByteArrayRegion(array, 0, audio.size(),
                                          reinterpret_cast<const jbyte*>(audio.data()));
        return array;
    } catch (const std::exception& error) {
        if (!env->ExceptionCheck())
            env->ThrowNew(env->FindClass("java/lang/IllegalArgumentException"), error.what());
        return nullptr;
    }
}
}

extern "C" JNIEXPORT jbyteArray JNICALL
Java_com_voxlab_android_NativeAudio_render(JNIEnv* env, jobject, jstring engine, jstring mode,
                                          jstring resources, jbyteArray text, jobjectArray controls) {
    return result(env, [&] {
        return render_voice(string(env, engine), string(env, mode), string(env, resources),
                            bytes(env, text), arguments(env, controls));
    });
}

extern "C" JNIEXPORT jbyteArray JNICALL
Java_com_voxlab_android_NativeAudio_effect(JNIEnv* env, jobject, jbyteArray wav, jstring name,
                                          jobjectArray controls, jdouble mix_percent) {
    return result(env, [&] {
        auto output = bytes(env, wav);
        constexpr std::size_t header = 44;
        if (output.size() <= header || (output.size() - header) % 2)
            throw std::runtime_error("Invalid render audio.");
        if (!(mix_percent >= 0 && mix_percent <= 100))
            throw std::runtime_error("Invalid wet mix.");
        if (mix_percent == 0) return output;
        const auto mix = mix_percent / 100;
        auto params = arguments(env, controls);
        std::vector<char*> argv;
        for (auto& param : params) argv.push_back(param.data());
        const auto size = (output.size() - header) / 2;
        std::vector<float> dry(size);
        for (std::size_t i = 0; i < size; ++i) {
            std::int16_t sample;
            std::memcpy(&sample, output.data() + header + 2 * i, 2);
            dry[i] = sample / 32768.0f;
        }
        auto wet = dry;
        if (!voice_lab::apply_daisy_effect(wet, string(env, name), argv.size(), argv.data()))
            throw std::runtime_error("Unsupported DaisySP effect.");
        float peak = 0;
        for (std::size_t i = 0; i < size; ++i) {
            const auto envelope = std::min({1.0, i / 48.0, (size - i - 1) / 48.0});
            wet[i] = dry[i] * (1 - mix) + wet[i] * mix * envelope;
            if (!std::isfinite(wet[i])) throw std::runtime_error("Effect produced invalid audio.");
            peak = std::max(peak, std::abs(wet[i]));
        }
        const auto gain = 32767 * (peak > 0 ? std::min(1.0, 0.95 / peak) : 1.0);
        for (std::size_t i = 0; i < size; ++i) {
            const auto sample = static_cast<std::int16_t>(std::nearbyint(wet[i] * gain));
            std::memcpy(output.data() + header + 2 * i, &sample, 2);
        }
        return output;
    });
}

extern "C" JNIEXPORT jbyteArray JNICALL
Java_com_voxlab_android_NativeAudio_phones(JNIEnv* env, jobject, jbyteArray text, jboolean rhythm) {
    return result(env, [&] { return analyze_voice(bytes(env, text), rhythm); });
}
