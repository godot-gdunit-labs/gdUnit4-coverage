// Copyright (c) 2026 Mike Schulze
// MIT License - See LICENSE file in the repository root for full license text

#include "line_hit_recorder.h"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/core/defs.hpp>
#include <godot_cpp/godot.hpp>
#include <godot_cpp/variant/string_name.hpp>

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <unordered_map>

namespace gdunit4_coverage {

namespace {

// Signature of the hook the gdcov engine patch calls for every executed
// GDScript line: the interned StringName data of the script path and the line.
using CoverageLineHook = void (*)(const void *p_source, int32_t p_line);
using SetCoverageLineHook = void (*)(CoverageLineHook p_hook);

// GDExtension interface function added by the gdcov engine patch.
constexpr const char *SET_HOOK_FUNCTION = "gdcov_set_coverage_line_hook";

static_assert(sizeof(godot::StringName) == sizeof(void *), "godot::StringName must wrap the engine's interned data pointer");

struct ScriptTable {
	// Keeps the engine's interned name alive, so its data pointer stays a
	// unique key for as long as this table exists.
	godot::StringName source;
	const void *key = nullptr;
	int32_t line_count = 0;
	std::unique_ptr<std::atomic<uint64_t>[]> counters; // Indexed by line.
	std::unique_ptr<bool[]> tracked; // Indexed by line.
};

// Immutable once published: script threads read it without locking and only
// touch the atomic counters.
struct HitTable {
	std::vector<ScriptTable> scripts;
	std::unordered_map<const void *, const ScriptTable *> by_key;
};

// The table the hook records into, nullptr while stopped.
std::atomic<const HitTable *> active_table{ nullptr };

// Every table built in this process. A script thread may still be inside the
// hook with an older table, so tables are only freed by shutdown().
std::mutex tables_mutex;
std::vector<std::unique_ptr<HitTable>> tables;

SetCoverageLineHook set_hook = nullptr;
bool hook_probed = false;

// The script last looked up by this thread. Consecutive line events almost
// always come from the same script, so the common case is two pointer
// compares instead of a hash lookup. Tables are never freed while recording
// and the tracked names are kept alive by their table, so a cached pointer
// never refers to another tracked script.
struct LookupCache {
	const void *source = nullptr;
	const HitTable *table = nullptr;
	const ScriptTable *script = nullptr;
};
thread_local LookupCache lookup_cache;

const void *interned_key(const godot::StringName &p_name) {
	return *reinterpret_cast<const void *const *>(p_name._native_ptr());
}

void record(const HitTable *table, const void *p_source, int32_t p_line) {
	LookupCache &cache = lookup_cache;
	if (cache.source != p_source || cache.table != table) {
		const auto it = table->by_key.find(p_source);
		cache.source = p_source;
		cache.table = table;
		cache.script = it != table->by_key.end() ? it->second : nullptr;
	}
	const ScriptTable *script = cache.script;
	if (script == nullptr || p_line < 0 || p_line >= script->line_count || !script->tracked[p_line]) {
		return;
	}
	script->counters[p_line].fetch_add(1, std::memory_order_relaxed);
}

void on_line(const void *p_source, int32_t p_line) {
	const HitTable *table = active_table.load(std::memory_order_acquire);
	if (table != nullptr) {
		record(table, p_source, p_line);
	}
}

std::unique_ptr<HitTable> build_table(const LineHitRecorder::ScriptLines &p_lines) {
	std::unique_ptr<HitTable> table = std::make_unique<HitTable>();
	table->scripts.reserve(p_lines.size());
	for (const auto &entry : p_lines) {
		const godot::PackedInt32Array &lines = entry.second;
		int32_t line_count = 0;
		for (int64_t i = 0; i < lines.size(); i++) {
			if (lines[i] >= line_count) {
				line_count = lines[i] + 1;
			}
		}
		if (line_count == 0) {
			continue;
		}
		ScriptTable &script = table->scripts.emplace_back();
		script.source = godot::StringName(entry.first);
		script.key = interned_key(script.source);
		script.line_count = line_count;
		script.counters = std::make_unique<std::atomic<uint64_t>[]>(line_count);
		script.tracked = std::make_unique<bool[]>(line_count);
		for (int32_t line = 0; line < line_count; line++) {
			script.counters[line].store(0, std::memory_order_relaxed);
			script.tracked[line] = false;
		}
		for (int64_t i = 0; i < lines.size(); i++) {
			if (lines[i] >= 0) {
				script.tracked[lines[i]] = true;
			}
		}
	}
	for (const ScriptTable &script : table->scripts) {
		table->by_key[script.key] = &script;
	}
	return table;
}

std::map<godot::String, LineHitRecorder::LineHits> collect_table(const HitTable &p_table) {
	std::map<godot::String, LineHitRecorder::LineHits> result;
	for (const ScriptTable &script : p_table.scripts) {
		LineHitRecorder::LineHits hits;
		for (int32_t line = 0; line < script.line_count; line++) {
			const uint64_t count = script.counters[line].load(std::memory_order_relaxed);
			if (script.tracked[line] && count > 0) {
				hits.emplace_back(line, count);
			}
		}
		if (!hits.empty()) {
			result[godot::String(script.source)] = std::move(hits);
		}
	}
	return result;
}

const HitTable *latest_table() {
	std::lock_guard<std::mutex> lock(tables_mutex);
	return tables.empty() ? nullptr : tables.back().get();
}

} // namespace

bool LineHitRecorder::is_supported() {
	if (!hook_probed) {
		hook_probed = true;
		// A stock binary reports the unknown interface function as an error;
		// the probe is expected to fail there, so the message is muted.
		godot::Engine *engine = godot::Engine::get_singleton();
		const bool print_errors = engine->is_printing_error_messages();
		engine->set_print_error_messages(false);
		set_hook = reinterpret_cast<SetCoverageLineHook>(godot::gdextension_interface::get_proc_address(SET_HOOK_FUNCTION));
		engine->set_print_error_messages(print_errors);
	}
	return set_hook != nullptr;
}

bool LineHitRecorder::start(const ScriptLines &p_lines) {
	if (!is_supported()) {
		return false;
	}
	std::unique_ptr<HitTable> table = build_table(p_lines);
	const HitTable *published = table.get();
	{
		std::lock_guard<std::mutex> lock(tables_mutex);
		tables.push_back(std::move(table));
	}
	active_table.store(published, std::memory_order_release);
	set_hook(&on_line);
	return true;
}

void LineHitRecorder::stop() {
	if (set_hook != nullptr) {
		set_hook(nullptr);
	}
	active_table.store(nullptr, std::memory_order_release);
}

std::map<godot::String, LineHitRecorder::LineHits> LineHitRecorder::collect() {
	const HitTable *table = latest_table();
	return table != nullptr ? collect_table(*table) : std::map<godot::String, LineHits>();
}

std::map<godot::String, LineHitRecorder::LineHits> LineHitRecorder::replay(const ScriptLines &p_lines, const std::vector<std::pair<godot::String, int32_t>> &p_events) {
	const std::unique_ptr<HitTable> table = build_table(p_lines);
	for (const auto &event : p_events) {
		const godot::StringName source(event.first);
		record(table.get(), interned_key(source), event.second);
	}
	std::map<godot::String, LineHits> hits = collect_table(*table);
	// The table is freed below and a later one may reuse its address: drop the
	// cached pointers into it.
	lookup_cache = LookupCache();
	return hits;
}

void LineHitRecorder::shutdown() {
	stop();
	std::lock_guard<std::mutex> lock(tables_mutex);
	tables.clear();
}

} // namespace gdunit4_coverage
