#include "rhythm_scheduler.hpp"

#include <algorithm>
#include <limits>
#include <memory>
#include <new>

namespace voice_experiment {
namespace {

constexpr unsigned kMaxTicks = 64;
constexpr unsigned kTicksPerBeat = 4;
constexpr std::int64_t kUnreachable = std::numeric_limits<std::int64_t>::max();

struct Budget {
    std::uint32_t natural = 0;
    std::uint32_t minimum = 0;
    std::uint32_t maximum = 0;
};

std::uint64_t sample_at(std::uint32_t milliseconds, std::uint32_t rate) {
    return (std::uint64_t{milliseconds} * rate + 500) / 1000;
}

void allocate(const std::vector<PhoneDuration>& profiles, PhoneGroup group,
              std::uint32_t target, std::uint32_t natural,
              std::vector<std::uint16_t>& durations) {
    const bool grow = target >= natural;
    auto remaining = grow ? target - natural : natural - target;
    for (auto i = group.begin; i < group.end; ++i) durations[i] = profiles[i].baseline_ms;
    while (remaining) {
        std::uint32_t weight_sum = 0;
        std::array<std::uint32_t, kMaxRhythmPhones> weights{};
        for (auto i = group.begin; i < group.end; ++i) {
            const auto p = profiles[i];
            const unsigned room = grow ? p.max_ms - durations[i] : durations[i] - p.min_ms;
            weights[i] = grow ? (room ? p.stretch_weight : 0) : room * p.stretch_weight;
            weight_sum += weights[i];
        }
        const auto batch = remaining;
        std::array<std::uint32_t, kMaxRhythmPhones> remainders{};
        for (auto i = group.begin; i < group.end; ++i) {
            if (!weights[i]) continue;
            const auto p = profiles[i];
            const unsigned room = grow ? p.max_ms - durations[i] : durations[i] - p.min_ms;
            const auto numerator = std::uint64_t{batch} * weights[i];
            const auto share = std::min<std::uint64_t>(room, numerator / weight_sum);
            if (grow) durations[i] += share;
            else durations[i] -= share;
            remaining -= share;
            if (share < room) remainders[i] = numerator % weight_sum;
        }
        while (remaining) {
            const auto begin = remainders.begin() + group.begin;
            const auto end = remainders.begin() + group.end;
            const auto best = std::max_element(begin, end);
            if (!*best) break;
            const auto index = best - remainders.begin();
            if (grow) ++durations[index];
            else --durations[index];
            *best = 0;
            --remaining;
        }
    }
}

}  // namespace

PlanStatus schedule(const AnalyzedPhrase& phrase, const RhythmConfig& config,
                    const DurationProfile& profile, std::uint32_t sample_rate,
                    std::uint32_t max_samples, SpeechPlan& plan) {
    plan = {};
    if (config.bpm < 40 || config.bpm > 240 ||
        (config.beats != 1 && config.beats != 2 && config.beats != 4 &&
         config.beats != 8 && config.beats != 12 && config.beats != 16) ||
        (config.grid_ticks != 1 && config.grid_ticks != 2 && config.grid_ticks != 4) ||
        sample_rate < 1000) return PlanStatus::invalid_config;
    if (phrase.phones.size() > kMaxRhythmPhones) return PlanStatus::capacity_exceeded;
    if (phrase.phones.empty()) return PlanStatus::unsupported_word;

    const unsigned ticks = config.beats * kTicksPerBeat;
    const unsigned slots = ticks / config.grid_ticks;
    const auto denominator = config.bpm * kTicksPerBeat;
    const auto at = [&](unsigned slot) {
        return (std::uint64_t{slot} * config.grid_ticks * 60 * sample_rate +
                denominator / 2) / denominator;
    };
    if (at(slots) > max_samples) return PlanStatus::capacity_exceeded;

    std::vector<PhoneGroup> whole;
    const std::vector<PhoneGroup>* groups = &phrase.words;
    switch (config.pattern) {
        case RhythmPattern::words:
        case RhythmPattern::sparse:
            break;
        case RhythmPattern::syllables:
            groups = &phrase.syllables;
            break;
        case RhythmPattern::whole:
            whole.push_back({0, static_cast<std::uint16_t>(phrase.phones.size())});
            groups = &whole;
            break;
        default: return PlanStatus::invalid_config;
    }
    const auto count = groups->size();
    if (!count) return PlanStatus::unsupported_word;
    if (count > slots) return PlanStatus::no_fit;

    std::vector<PhoneDuration> profiles;
    profiles.reserve(phrase.phones.size());
    for (const auto& phone : phrase.phones) {
        const auto p = profile.for_phone(phone.name());
        if (!p.min_ms || p.min_ms > p.baseline_ms || p.baseline_ms > p.max_ms || !p.stretch_weight) {
            return PlanStatus::unsupported_engine;
        }
        profiles.push_back(p);
    }

    const bool four_beat_sparse_slots = config.pattern == RhythmPattern::sparse &&
        config.beats >= 12 && count == 2;
    std::vector<Budget> budgets(count);
    std::vector<unsigned> rest_slots(count, 0);
    std::uint32_t natural_total = 0;
    unsigned available_slots = slots;
    unsigned next_phone = 0;
    for (std::size_t g = 0; g < count; ++g) {
        const auto group = (*groups)[g];
        if (group.begin != next_phone || group.end <= group.begin ||
            group.end > profiles.size()) return PlanStatus::unsupported_word;
        next_phone = group.end;
        auto& budget = budgets[g];
        for (auto i = group.begin; i < group.end; ++i) {
            budget.natural += profiles[i].baseline_ms;
            budget.minimum += profiles[i].min_ms;
            budget.maximum += profiles[i].max_ms;
        }
        natural_total += budget.natural;
        if (g + 1 < count && (config.pattern == RhythmPattern::sparse || group.punctuation_after)) {
            rest_slots[g] = four_beat_sparse_slots ? 4 * kTicksPerBeat / config.grid_ticks : 1;
            if (rest_slots[g] >= available_slots) return PlanStatus::no_fit;
            available_slots -= rest_slots[g];
        }
    }
    if (next_phone != profiles.size()) return PlanStatus::unsupported_word;
    if (count > available_slots) return PlanStatus::no_fit;

    // Solve backward. Ascending end offsets and strict improvement retain
    // the lexicographically earliest sequence of boundaries on ties.
    const auto stride = slots + 1;
    std::unique_ptr<std::uint8_t[]> choices(new (std::nothrow) std::uint8_t[count * stride]);
    if (!choices) return PlanStatus::capacity_exceeded;
    std::array<std::int64_t, kMaxTicks + 1> next_costs;
    std::array<std::int64_t, kMaxTicks + 1> costs;
    next_costs.fill(kUnreachable);
    next_costs[slots] = 0;
    for (std::size_t g = count; g-- > 0;) {
        const auto& budget = budgets[g];
        const auto group = (*groups)[g];
        costs.fill(kUnreachable);
        const auto preferred = four_beat_sparse_slots && config.beats == 12
            ? 4 * kTicksPerBeat * 1000 / config.grid_ticks
            : std::int64_t{available_slots} * budget.natural * 1000 / natural_total;
        for (unsigned start = 0; start < slots; ++start) {
            const bool offbeat = (start * config.grid_ticks) % kTicksPerBeat != 0;
            const bool stressed = group.stress == Stress::primary || group.stress == Stress::secondary;
            const int stress_cost = config.pattern == RhythmPattern::syllables && stressed && offbeat
                ? (group.stress == Stress::primary ? 12000 : 6000) : 0;
            auto& current = costs[start];
            for (unsigned end = start + 1; end + rest_slots[g] <= slots; ++end) {
                const auto future = next_costs[end + rest_slots[g]];
                if (future == kUnreachable) continue;
                if (at(end) - at(start) < sample_at(budget.minimum, sample_rate)) continue;
                const auto delta = std::int64_t{end - start} * 1000 - preferred;
                const auto cost = future + delta * delta / std::max<std::int64_t>(1, preferred) + stress_cost;
                if (cost < current) {
                    current = cost;
                    choices[g * stride + start] = end;
                }
            }
        }
        next_costs.swap(costs);
    }
    if (next_costs[0] == kUnreachable) return PlanStatus::no_fit;

    plan.config = config;
    plan.sample_rate = sample_rate;
    plan.total_samples = at(slots);
    plan.phones.reserve(phrase.phones.size());
    plan.events.reserve(count * 2);
    std::vector<std::uint16_t> durations(phrase.phones.size());
    unsigned start = 0;
    for (std::size_t g = 0; g < count; ++g) {
        const auto end = choices[g * stride + start];
        const auto next = end + rest_slots[g];
        const auto begin_sample = static_cast<std::uint32_t>(at(start));
        const auto end_sample = static_cast<std::uint32_t>(at(end));
        const auto group = (*groups)[g];
        const auto& budget = budgets[g];
        auto target_ms = static_cast<std::uint32_t>((std::uint64_t{end_sample - begin_sample} * 1000) / sample_rate);
        target_ms = std::clamp(target_ms, budget.minimum, budget.maximum);
        allocate(profiles, group, target_ms, budget.natural, durations);
        std::uint32_t elapsed_ms = 0;
        auto offset = begin_sample;
        for (auto i = group.begin; i < group.end; ++i) {
            elapsed_ms += durations[i];
            const auto boundary = begin_sample + static_cast<std::uint32_t>(sample_at(elapsed_ms, sample_rate));
            plan.phones.push_back({offset, boundary, durations[i]});
            offset = boundary;
        }
        plan.events.push_back({begin_sample, offset, group.begin, group.end});
        const auto next_sample = static_cast<std::uint32_t>(at(next));
        if (offset < next_sample) plan.events.push_back({offset, next_sample, group.end, group.end});
        start = next;
    }
    return PlanStatus::ok;
}

}  // namespace voice_experiment
