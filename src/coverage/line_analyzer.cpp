// Copyright (c) 2026 Mike Schulze
// MIT License - See LICENSE file in the repository root for full license text

#include "line_analyzer.h"

#include <godot_cpp/variant/char_utils.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/variant.hpp>

#include <set>
#include <utility>
#include <vector>

namespace gdunit4_coverage {

// The physical lines of p_source without their line terminators. A script
// saved with CRLF line endings (e.g. by a Windows git checkout) reaches the
// runner with a '\r' at the end of every line, while the script editor hands
// over LF text: without the '\r' both see the same lines, so a trailing
// backslash or a lambda ':' stays the last character of its line.
static godot::PackedStringArray split_lines(const godot::String &p_source) {
	godot::PackedStringArray lines = p_source.split("\n");
	for (int64_t i = 0; i < lines.size(); i++) {
		if (lines[i].ends_with("\r")) {
			lines.set(i, lines[i].left(-1));
		}
	}
	return lines;
}

// Length of the code part of a single line: everything before a '#' that is
// not inside a string literal. A line inside a multiline string is never
// passed in - those are continuation lines.
static int64_t code_length(const godot::String &p_line) {
	const int64_t length = p_line.length();
	char32_t quote = 0;
	int64_t i = 0;
	while (i < length) {
		const char32_t c = p_line[i];
		if (quote != 0) {
			if (c == '\\') {
				i += 2;
				continue;
			}
			if (c == quote) {
				quote = 0;
			}
		} else if (c == '#') {
			return i;
		} else if (c == '"' || c == '\'') {
			quote = c;
		}
		i++;
	}
	return length;
}

// The line without its trailing comment and surrounding whitespace.
static godot::String code_of(const godot::String &p_line) {
	return p_line.substr(0, code_length(p_line)).strip_edges();
}

// Position of the ':' that opens the block of a block statement (func, if,
// elif, else, match pattern), or -1. Colons inside brackets (parameter types,
// dictionary patterns) and string literals do not count.
static int64_t block_colon(const godot::String &p_code) {
	int64_t depth = 0;
	char32_t quote = 0;
	for (int64_t i = 0; i < p_code.length(); i++) {
		const char32_t c = p_code[i];
		if (quote != 0) {
			if (c == '\\') {
				i++;
			} else if (c == quote) {
				quote = 0;
			}
		} else if (c == '"' || c == '\'') {
			quote = c;
		} else if (c == '(' || c == '[' || c == '{') {
			depth++;
		} else if ((c == ')' || c == ']' || c == '}') && depth > 0) {
			depth--;
		} else if (c == ':' && depth == 0) {
			return i;
		}
	}
	return -1;
}

// True when the block statement keeps its body on the same line, e.g.
// 'func f() -> int: return 1' or '1: return "one"'.
static bool has_inline_body(const godot::String &p_code) {
	const int64_t colon = block_colon(p_code);
	return colon >= 0 && !p_code.substr(colon + 1).strip_edges().is_empty();
}

// The code after leading annotations ('@export', '@rpc("any_peer")', ...),
// empty for a standalone annotation line.
static godot::String without_annotations(const godot::String &p_code) {
	godot::String code = p_code;
	while (code.begins_with("@")) {
		int64_t end = 1;
		while (end < code.length() && godot::is_unicode_identifier_continue(code[end])) {
			end++;
		}
		if (end < code.length() && code[end] == '(') {
			int64_t depth = 0;
			for (; end < code.length(); end++) {
				if (code[end] == '(') {
					depth++;
				} else if (code[end] == ')' && --depth == 0) {
					end++;
					break;
				}
			}
		}
		code = code.substr(end).strip_edges();
	}
	return code;
}

// p_code starts with the keyword p_keyword, followed by whitespace or '('
// ('if x:', 'if(x):').
static bool begins_with_keyword(const godot::String &p_code, const char *p_keyword) {
	const godot::String keyword(p_keyword);
	if (!p_code.begins_with(keyword)) {
		return false;
	}
	if (p_code.length() == keyword.length()) {
		return true;
	}
	const char32_t next = p_code[keyword.length()];
	return next == ' ' || next == '\t' || next == '(';
}

static bool is_function_declaration(const godot::String &p_code) {
	return p_code.begins_with("func ") || p_code.begins_with("static func ");
}

// Lines verified to never emit OPCODE_LINE (see prototype measurements):
// function signatures, 'else:' and standalone annotations never fired;
// declarations (extends, class_name, signal, enum, const) are resolved at
// compile time. A body on the same line as 'func ...:' or 'else:' does fire:
// the VM reports every statement with its own start line. Local variables
// fire also without a value, member variables without a value only with a
// type other than Variant (tests/line_hit_recorder_test.gd).
static bool is_executable_candidate(const godot::String &p_stripped) {
	if (p_stripped.is_empty() || p_stripped.begins_with("#")) {
		return false;
	}
	// '@export var x', '@abstract func f()': the annotated code decides.
	const godot::String code = without_annotations(code_of(p_stripped));
	if (code.is_empty()) {
		return false;
	}
	if (is_function_declaration(code)) {
		return has_inline_body(code);
	}
	if (code == "else:") {
		return false;
	}
	if (code.begins_with("extends ") || code == "extends") {
		return false;
	}
	if (code.begins_with("class_name ") || code.begins_with("class ")) {
		return false;
	}
	if (code.begins_with("signal ")) {
		return false;
	}
	if (begins_with_keyword(code, "enum") || code.begins_with("enum{")) {
		return false;
	}
	if (code.begins_with("const ")) {
		return false;
	}
	return true;
}

// A member 'var' (also 'static var') without a value that is untyped or
// typed 'Variant': the compiler emits no code for it, so it never fires. A
// member with a value fires for the value, one with another type for its
// default value. Local variables always fire.
static bool is_valueless_variant_member(const godot::String &p_code) {
	godot::String rest;
	if (p_code.begins_with("var ")) {
		rest = p_code.substr(4);
	} else if (p_code.begins_with("static var ")) {
		rest = p_code.substr(11);
	} else {
		return false;
	}
	rest = rest.strip_edges();
	int64_t name_end = 0;
	while (name_end < rest.length() && godot::is_unicode_identifier_continue(rest[name_end])) {
		name_end++;
	}
	rest = rest.substr(name_end).strip_edges();
	if (rest.is_empty()) {
		return true;
	}
	if (rest[0] != ':' || rest.begins_with(":=")) {
		return false;
	}
	// ': Type', ': Type = value' or ': Type:' (property with accessors).
	int64_t depth = 0;
	int64_t type_end = 1;
	for (; type_end < rest.length(); type_end++) {
		const char32_t c = rest[type_end];
		if (c == '[' || c == '(') {
			depth++;
		} else if ((c == ']' || c == ')') && depth > 0) {
			depth--;
		} else if (depth == 0 && c == '=') {
			return false;
		} else if (depth == 0 && c == ':') {
			break;
		}
	}
	const godot::String type = rest.substr(1, type_end - 1).strip_edges();
	return type.is_empty() || type == "Variant";
}

// True for a line that opens a block of statements run as code: a function
// without an inline body, also when its signature continues on the next
// lines ('func f('), or a member 'var' whose block holds accessors or a
// lambda ('var x: int:', 'var f = func():').
static bool opens_code_block(const godot::String &p_code) {
	if (is_function_declaration(p_code)) {
		return !has_inline_body(p_code);
	}
	return p_code.ends_with(":") && (p_code.begins_with("var ") || p_code.begins_with("static var "));
}

// True for a member 'var' line whose block holds accessors ('var x: int:').
static bool opens_accessor_block(const godot::String &p_code) {
	return !is_function_declaration(p_code) && opens_code_block(p_code);
}

// The header of a property accessor without an inline body ('get:',
// 'set(value):'): like a function signature it never fires.
static bool is_accessor_header(const godot::String &p_code) {
	const bool accessor = p_code.begins_with("get:") || begins_with_keyword(p_code, "get") || begins_with_keyword(p_code, "set");
	return accessor && block_colon(p_code) >= 0 && !has_inline_body(p_code);
}

// Width of the leading whitespace; GDScript enforces consistent indentation
// per file, so the raw prefix length is a valid nesting comparison.
static int64_t indent_width(const godot::String &p_line) {
	int64_t width = 0;
	while (width < p_line.length() && (p_line[width] == '\t' || p_line[width] == ' ')) {
		width++;
	}
	return width;
}

static bool is_blank_or_comment(const godot::String &p_stripped) {
	return p_stripped.is_empty() || p_stripped.begins_with("#");
}

// A multiline lambda inside brackets ('connect(func():' at the end of a line):
// GDScript re-enables indentation for its body, so the body lines are
// statements of their own, not continuation lines of the enclosing statement.
struct LambdaFrame {
	// Bracket depth at the lambda's ':'; body lines sit at this depth.
	int64_t bracket_depth = 0;
	// Indent of the line holding the lambda header; the body is deeper.
	int64_t header_indent = 0;
	// The statement the lambda belongs to, restored when the body ends.
	int32_t statement_start = 0;
};

// Lexical state carried across physical lines: open bracket depth (implicit
// line continuation), an unterminated triple-quoted string, an explicit
// trailing-backslash continuation and the open multiline lambda bodies. A
// line that starts inside a bracket, string or backslash continuation
// continues the previous statement - the VM attributes the whole statement
// to its first line, so continuation lines never emit their own OPCODE_LINE.
// Lambda body lines are the exception: each statement emits its own.
struct LineScanState {
	int64_t bracket_depth = 0;
	bool in_multiline_string = false;
	char32_t string_quote = 0;
	bool backslash_continuation = false;
	std::vector<LambdaFrame> lambdas;
	// 1-based first line of the statement the scan is in.
	int32_t statement_start = 0;
};

// Classifies the physical line p_line_number (1-based) before it is scanned:
// returns the first line of the statement it continues, or 0 when the line
// starts a statement (or is a blank/comment line inside a lambda body).
static int32_t begin_line(const godot::String &p_line, int32_t p_line_number, LineScanState &r_state) {
	// A lambda closed in the middle of a line leaves its frame behind.
	while (!r_state.lambdas.empty() && r_state.lambdas.back().bracket_depth > r_state.bracket_depth) {
		r_state.statement_start = r_state.lambdas.back().statement_start;
		r_state.lambdas.pop_back();
	}
	if (!r_state.in_multiline_string && !r_state.backslash_continuation && !r_state.lambdas.empty() &&
			r_state.lambdas.back().bracket_depth == r_state.bracket_depth) {
		if (is_blank_or_comment(p_line.strip_edges())) {
			return 0;
		}
		const int64_t indent = indent_width(p_line);
		while (!r_state.lambdas.empty() && r_state.lambdas.back().bracket_depth == r_state.bracket_depth &&
				indent <= r_state.lambdas.back().header_indent) {
			r_state.statement_start = r_state.lambdas.back().statement_start;
			r_state.lambdas.pop_back();
		}
		if (!r_state.lambdas.empty() && r_state.lambdas.back().bracket_depth == r_state.bracket_depth) {
			r_state.statement_start = p_line_number;
			return 0;
		}
	}
	if (r_state.bracket_depth > 0 || r_state.in_multiline_string || r_state.backslash_continuation) {
		return r_state.statement_start;
	}
	r_state.statement_start = p_line_number;
	return 0;
}

static bool is_identifier_start(char32_t p_char) {
	return p_char == '_' || godot::is_unicode_identifier_start(p_char);
}

// Advances the scan state over one physical line, honoring string literals
// (single- and triple-quoted, raw), comments, brackets, a trailing backslash
// and a lambda header ('func(...) -> T:') that ends the line inside brackets.
static void scan_line(const godot::String &p_line, LineScanState &r_state) {
	const int64_t length = p_line.length();
	bool in_string = r_state.in_multiline_string;
	bool triple = r_state.in_multiline_string;
	bool raw = false;
	char32_t quote = r_state.string_quote;
	char32_t last_code_char = 0;
	// Bracket depth of the last 'func' keyword inside brackets, -1 for none.
	int64_t lambda_depth = -1;
	int64_t i = 0;
	while (i < length) {
		const char32_t c = p_line[i];
		if (in_string) {
			if (!raw && c == '\\') {
				i += 2;
				continue;
			}
			if (c == quote && (!triple || (i + 2 < length && p_line[i + 1] == quote && p_line[i + 2] == quote))) {
				in_string = false;
				i += triple ? 3 : 1;
				continue;
			}
			i++;
			continue;
		}
		if (c == '#') {
			break;
		}
		if (c == '"' || c == '\'') {
			in_string = true;
			quote = c;
			raw = last_code_char == 'r' || last_code_char == 'R';
			triple = i + 2 < length && p_line[i + 1] == c && p_line[i + 2] == c;
			last_code_char = c;
			i += triple ? 3 : 1;
			continue;
		}
		if (is_identifier_start(c)) {
			int64_t end = i + 1;
			while (end < length && godot::is_unicode_identifier_continue(p_line[end])) {
				end++;
			}
			if (r_state.bracket_depth > 0 && end - i == 4 && p_line.substr(i, 4) == "func") {
				lambda_depth = r_state.bracket_depth;
			}
			last_code_char = p_line[end - 1];
			i = end;
			continue;
		}
		if (c == '(' || c == '[' || c == '{') {
			r_state.bracket_depth++;
		} else if (c == ')' || c == ']' || c == '}') {
			if (r_state.bracket_depth > 0) {
				r_state.bracket_depth--;
			}
			if (lambda_depth > r_state.bracket_depth) {
				lambda_depth = -1;
			}
		}
		if (c != ' ' && c != '\t') {
			last_code_char = c;
		}
		i++;
	}
	// Only a triple-quoted string survives the line break; a single-quoted
	// string left open at EOL is a syntax error, not a continuation.
	r_state.in_multiline_string = in_string && triple;
	r_state.string_quote = r_state.in_multiline_string ? quote : 0;
	r_state.backslash_continuation = !in_string && last_code_char == '\\';
	if (!in_string && last_code_char == ':' && lambda_depth > 0 && lambda_depth == r_state.bracket_depth) {
		LambdaFrame frame;
		frame.bracket_depth = r_state.bracket_depth;
		frame.header_indent = indent_width(p_line);
		frame.statement_start = r_state.statement_start;
		r_state.lambdas.push_back(frame);
	}
}

godot::PackedInt32Array GdScriptLineAnalyzer::candidate_lines(const godot::String &p_source) {
	godot::PackedInt32Array result;
	const godot::PackedStringArray lines = split_lines(p_source);
	LineScanState state;
	// The open function and accessor blocks: a 'var' inside one is a local
	// variable.
	struct CodeBlock {
		int64_t indent = 0;
		bool accessors = false;
	};
	std::vector<CodeBlock> code_blocks;
	for (int64_t i = 0; i < lines.size(); i++) {
		const int32_t line_number = static_cast<int32_t>(i + 1);
		const bool continuation = begin_line(lines[i], line_number, state) != 0;
		const bool in_lambda = !state.lambdas.empty();
		scan_line(lines[i], state);
		const godot::String stripped = lines[i].strip_edges();
		if (continuation || is_blank_or_comment(stripped)) {
			continue;
		}
		const int64_t indent = indent_width(lines[i]);
		while (!code_blocks.empty() && indent <= code_blocks.back().indent) {
			code_blocks.pop_back();
		}
		const godot::String code = without_annotations(code_of(stripped));
		const bool is_member = code_blocks.empty() && !in_lambda;
		const bool is_accessor = !code_blocks.empty() && code_blocks.back().accessors && is_accessor_header(code);
		if (is_executable_candidate(stripped) && !is_accessor && !(is_member && is_valueless_variant_member(code))) {
			result.push_back(line_number);
		}
		if (opens_code_block(code)) {
			code_blocks.push_back({ indent, opens_accessor_block(code) });
		}
	}
	return result;
}

bool GdScriptLineAnalyzer::matches_report_lines(const godot::String &p_source, const godot::Array &p_report_lines) {
	const godot::PackedInt32Array candidates = candidate_lines(p_source);
	std::set<int32_t> reported;
	for (int64_t i = 0; i < p_report_lines.size(); i++) {
		reported.insert(static_cast<int32_t>(int64_t(p_report_lines[i])));
	}
	std::set<int32_t> expected(candidates.ptr(), candidates.ptr() + candidates.size());
	// Reports of older versions carry no declaration line records.
	if (reported == expected) {
		return true;
	}
	for (const FunctionInfo &function : functions(p_source, candidates)) {
		if (function.body_line > 0) {
			expected.insert(function.declaration_line);
		}
	}
	return reported == expected;
}

godot::PackedInt32Array GdScriptLineAnalyzer::continuation_starts(const godot::String &p_source) {
	const godot::PackedStringArray lines = split_lines(p_source);
	godot::PackedInt32Array result;
	result.resize(lines.size());
	LineScanState state;
	for (int64_t i = 0; i < lines.size(); i++) {
		result[i] = begin_line(lines[i], static_cast<int32_t>(i + 1), state);
		scan_line(lines[i], state);
	}
	return result;
}

// Candidate lines are ascending, a binary search replaces the linear has().
static bool contains_sorted(const godot::PackedInt32Array &p_sorted, int32_t p_value) {
	const int64_t index = p_sorted.bsearch(p_value, true);
	return index < p_sorted.size() && p_sorted[index] == p_value;
}

// First candidate executable line after p_after_line whose indent is deeper
// than p_indent (= the first line of the block body). Returns 0 when the
// block dedents before any candidate is found.
static int32_t block_body_target(const godot::PackedStringArray &p_lines, const godot::PackedInt32Array &p_candidates,
		int64_t p_after_line, int64_t p_indent) {
	for (int64_t i = p_after_line; i < p_lines.size(); i++) {
		const godot::String stripped = p_lines[i].strip_edges();
		if (is_blank_or_comment(stripped)) {
			continue;
		}
		if (indent_width(p_lines[i]) <= p_indent) {
			return 0;
		}
		const int32_t line = static_cast<int32_t>(i + 1);
		if (contains_sorted(p_candidates, line)) {
			return line;
		}
	}
	return 0;
}

std::vector<FunctionInfo> GdScriptLineAnalyzer::functions(const godot::String &p_source, const godot::PackedInt32Array &p_candidate_lines) {
	std::vector<FunctionInfo> result;
	const godot::PackedStringArray lines = split_lines(p_source);
	// Enclosing inner classes (indent, name) of the current line, outermost first.
	std::vector<std::pair<int64_t, godot::String>> classes;
	for (int64_t i = 0; i < lines.size(); i++) {
		const godot::String stripped = lines[i].strip_edges();
		if (is_blank_or_comment(stripped)) {
			continue;
		}
		const int64_t indent = indent_width(lines[i]);
		while (!classes.empty() && classes.back().first >= indent) {
			classes.pop_back();
		}
		const godot::String code = without_annotations(code_of(stripped));
		if (begins_with_keyword(code, "class")) {
			const godot::String rest = code.substr(5).strip_edges();
			int64_t end = 0;
			while (end < rest.length() && godot::is_unicode_identifier_continue(rest[end])) {
				end++;
			}
			classes.emplace_back(indent, rest.substr(0, end));
			continue;
		}
		if (!is_function_declaration(code)) {
			continue;
		}
		// An abstract function ('@abstract func f()') has no block and never runs.
		if (block_colon(code) < 0 && !code.ends_with("(") && !code.ends_with(",")) {
			continue;
		}
		const int64_t name_start = code.begins_with("static func ") ? 12 : 5;
		const int64_t paren = code.find("(", name_start);
		if (paren <= name_start) {
			continue;
		}
		FunctionInfo info;
		info.name = code.substr(name_start, paren - name_start).strip_edges();
		for (auto it = classes.rbegin(); it != classes.rend() && !info.name.is_empty(); ++it) {
			info.name = it->second + "." + info.name;
		}
		info.declaration_line = static_cast<int32_t>(i + 1);
		if (has_inline_body(code)) {
			// 'func f() -> int: return 1': the signature never fires, so the
			// declaration line counts the body executions alone.
			info.body_line = info.declaration_line;
		} else {
			// First candidate executable line after the declaration = function body.
			const int64_t next = p_candidate_lines.bsearch(info.declaration_line, false);
			if (next < p_candidate_lines.size()) {
				info.body_line = p_candidate_lines[next];
			}
		}
		if (info.name.is_empty()) {
			continue;
		}
		result.push_back(info);
	}
	// LCOV requires unique function names per file. Inner class methods are
	// qualified with their class names above; names that still collide are
	// disambiguated with their declaration line.
	std::set<godot::String> names;
	for (FunctionInfo &function : result) {
		if (!names.insert(function.name).second) {
			function.name = function.name + "@" + godot::String::num_int64(function.declaration_line);
		}
	}
	return result;
}

// The false arm of an 'if'/'elif': the chain continuation at the same indent.
// An 'elif' line is itself executable (condition evaluation), so it is the
// taken-target directly; an 'else:' never fires, its body line is - for
// 'else: <statement>' that is the 'else' line itself. Returns 0 when the
// chain has no continuation (implicit fall-through).
static int32_t false_arm_target(const godot::PackedStringArray &p_lines, const godot::PackedInt32Array &p_candidates,
		int64_t p_branch_index, int64_t p_indent) {
	for (int64_t j = p_branch_index + 1; j < p_lines.size(); j++) {
		const godot::String stripped = p_lines[j].strip_edges();
		if (is_blank_or_comment(stripped)) {
			continue;
		}
		const int64_t indent = indent_width(p_lines[j]);
		if (indent > p_indent) {
			continue;
		}
		if (indent < p_indent) {
			return 0;
		}
		const godot::String code = code_of(stripped);
		if (begins_with_keyword(code, "elif")) {
			return static_cast<int32_t>(j + 1);
		}
		if (code == "else:") {
			return block_body_target(p_lines, p_candidates, j + 1, p_indent);
		}
		if (code.begins_with("else:")) {
			return static_cast<int32_t>(j + 1);
		}
		return 0;
	}
	return 0;
}

std::vector<BranchInfo> GdScriptLineAnalyzer::branches(const godot::String &p_source, const godot::PackedInt32Array &p_candidate_lines) {
	std::vector<BranchInfo> result;
	const godot::PackedStringArray lines = split_lines(p_source);
	for (int64_t i = 0; i < lines.size(); i++) {
		// Continuation lines of a multiline expression are not candidates; a
		// leading 'if'/'match' there is part of an expression, not a branch.
		if (!contains_sorted(p_candidate_lines, static_cast<int32_t>(i + 1))) {
			continue;
		}
		const godot::String code = code_of(lines[i].strip_edges());
		const int64_t indent = indent_width(lines[i]);

		if (begins_with_keyword(code, "if") || begins_with_keyword(code, "elif")) {
			// 'if c: <statement>' reports the condition and the true arm on
			// the same line - the arm hits cannot be told apart, so the branch
			// is not reported at all rather than reported wrong.
			if (has_inline_body(code)) {
				continue;
			}
			BranchInfo branch;
			branch.branch_line = static_cast<int32_t>(i + 1);
			branch.arm_lines.push_back(block_body_target(lines, p_candidate_lines, i + 1, indent));
			branch.arm_lines.push_back(false_arm_target(lines, p_candidate_lines, i, indent));
			result.push_back(branch);
			continue;
		}

		if (!begins_with_keyword(code, "match")) {
			continue;
		}
		// One arm per pattern: patterns sit on the first indent level inside
		// the match block; each arm's taken-target is its pattern body.
		BranchInfo branch;
		branch.branch_line = static_cast<int32_t>(i + 1);
		bool measured = false;
		int64_t pattern_indent = -1;
		for (int64_t j = i + 1; j < lines.size(); j++) {
			const godot::String pattern = lines[j].strip_edges();
			if (is_blank_or_comment(pattern)) {
				continue;
			}
			const int64_t pattern_line_indent = indent_width(lines[j]);
			if (pattern_line_indent <= indent) {
				break;
			}
			if (pattern_indent == -1) {
				pattern_indent = pattern_line_indent;
			}
			if (pattern_line_indent != pattern_indent) {
				continue;
			}
			const godot::String pattern_code = code_of(pattern);
			if (block_colon(pattern_code) < 0) {
				continue;
			}
			// A pattern line fires every time the pattern is tested, so an arm
			// with its body on the pattern line ('1: return "one"') has no
			// line of its own that counts the taken arm. It keeps its arm
			// number but is not measured.
			if (has_inline_body(pattern_code)) {
				branch.arm_lines.push_back(BranchInfo::ARM_NOT_MEASURED);
			} else {
				branch.arm_lines.push_back(block_body_target(lines, p_candidate_lines, j + 1, pattern_line_indent));
				measured = true;
			}
		}
		if (measured) {
			result.push_back(branch);
		}
	}
	return result;
}

} // namespace gdunit4_coverage
