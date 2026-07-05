extends RefCounted
## LCOV tracefile readers of the editor end-to-end test
## (coverage_e2e_driver.gd). A script is selected by the suffix of its "SF:"
## path.


## Extracts one script's record ("SF:" through "end_of_record") from the
## tracefile content.
static func script_block(content: String, path_suffix: String) -> String:
	var block := ""
	var in_block := false
	for line in content.split("
"):
		if line.begins_with("SF:"):
			in_block = line.replace("\\", "/").ends_with(path_suffix)
		if in_block:
			block += line + "
"
			if line == "end_of_record":
				return block
	return block


## Extracts the DA line hit counts of the script.
static func script_hits(content: String, path_suffix: String) -> Dictionary:
	var hits := {}
	var line_records := script_records(content, path_suffix, "DA:")
	for key: String in line_records:
		hits[int(key)] = line_records[key]
	return hits


## Extracts the BRDA taken counts of the script as "branch_line:arm" -> taken
## (never-reached '-' arms are reported as 0).
static func script_branches(content: String, path_suffix: String) -> Dictionary:
	var branches := {}
	var in_script := false
	for line in content.split("
"):
		if line.begins_with("SF:"):
			in_script = line.trim_prefix("SF:").ends_with(path_suffix)
		elif line == "end_of_record":
			in_script = false
		elif in_script and line.begins_with("BRDA:"):
			var parts := line.trim_prefix("BRDA:").split(",")
			if parts.size() == 4:
				branches["%s:%s" % [parts[0], parts[2]]] = 0 if parts[3] == "-" else int(parts[3])
	return branches


## Extracts the records of the given prefix ("DA:" line -> hits,
## "FNDA:" name -> calls) of the script.
static func script_records(content: String, path_suffix: String, prefix: String) -> Dictionary:
	var records := {}
	var in_script := false
	for line in content.split("
"):
		if line.begins_with("SF:"):
			in_script = line.trim_prefix("SF:").ends_with(path_suffix)
		elif line == "end_of_record":
			in_script = false
		elif in_script and line.begins_with(prefix):
			var parts := line.trim_prefix(prefix).split(",")
			if parts.size() == 2 and prefix == "DA:":
				records[parts[0]] = int(parts[1])
			elif parts.size() == 2:
				records[parts[1]] = int(parts[0])
	return records
