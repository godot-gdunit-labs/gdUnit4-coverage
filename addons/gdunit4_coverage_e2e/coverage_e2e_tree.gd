extends RefCounted
## Report panel tree checks of the editor end-to-end test
## (coverage_e2e_driver.gd): sorting, grouping, column widths and grips.


## Simulates a press, a horizontal move by delta_x and a release on the grip;
## returns the width of the grip's column afterwards.
static func drag_grip(grip: Control, delta_x: float) -> int:
	var tree := grip.get_parent() as Tree
	var column := grip.get_parent().get_children().filter(func(n: Node) -> bool: return n is Control).find(grip) + 1
	var start := Vector2(500, 10)
	var press := InputEventMouseButton.new()
	press.button_index = MOUSE_BUTTON_LEFT
	press.pressed = true
	press.global_position = start
	grip.gui_input.emit(press)
	var motion := InputEventMouseMotion.new()
	motion.global_position = start + Vector2(delta_x, 0)
	grip.gui_input.emit(motion)
	var release := InputEventMouseButton.new()
	release.button_index = MOUSE_BUTTON_LEFT
	release.pressed = false
	release.global_position = motion.global_position
	grip.gui_input.emit(release)
	return tree.get_column_width(column)


## True when the item has a nested directory child (segment name like
## "addons/", not a flat "res://..." path as before the polish).
static func has_directory_child(item: TreeItem) -> bool:
	var child := item.get_first_child()
	while child != null:
		var text := child.get_text(0)
		if text.ends_with("/") and not text.begins_with("res://"):
			return true
		child = child.get_next()
	return false


## Verifies the direct children are ordered by the given metric column:
## directories first, then scripts, each group sorted in the direction.
static func verify_children_sorted(parent: TreeItem, column: int, ascending: bool) -> String:
	var start_value := -1.0 if ascending else 101.0
	var previous_values := { true: start_value, false: start_value }
	var seen_script := false
	var child := parent.get_first_child()
	while child != null:
		var is_directory := is_directory_row(child)
		if is_directory and seen_script:
			return "directory row '%s' listed below a script row" % child.get_text(0)
		seen_script = seen_script or not is_directory
		var value: float = child.get_metadata(column)
		var previous: float = previous_values[is_directory]
		if (ascending and value < previous) or (not ascending and value > previous):
			return "tree children not sorted %s by column %d (%f after %f)" % [
				"ascending" if ascending else "descending", column, value, previous]
		previous_values[is_directory] = value
		child = child.get_next()
	return ""


## Directories must precede every script row on all tree levels.
static func verify_folders_first(item: TreeItem) -> String:
	var seen_script := false
	var child := item.get_first_child()
	while child != null:
		if is_directory_row(child):
			if seen_script:
				return "directory '%s' listed below a script under '%s'" % [child.get_text(0), item.get_text(0)]
		else:  # gdstyle:ignore=quality/no-else-return
			seen_script = true
		var failure := verify_folders_first(child)
		if not failure.is_empty():
			return failure
		child = child.get_next()
	return ""


static func is_directory_row(item: TreeItem) -> bool:
	var text := item.get_text(0)
	return text == "res://" or text.ends_with("/")


static func verify_columns_fit(tree: Tree) -> String:
	var font := tree.get_theme_font("font")
	var font_size := tree.get_theme_font_size("font_size")
	# Tree draws the cell content inside the column minus these insets.
	var insets := tree.get_theme_constant("h_separation") + tree.get_theme_constant("inner_item_margin_left") \
			+ tree.get_theme_constant("inner_item_margin_right")
	var item := tree.get_root().get_first_child()
	while item != null:
		for column: int in [1, 3]:
			var needed := font.get_string_size(item.get_text(column), HORIZONTAL_ALIGNMENT_LEFT, -1, font_size).x + insets
			if tree.get_column_width(column) < needed:
				return "column %d is %d px wide but '%s' needs %d px" % [
						column, tree.get_column_width(column), item.get_text(column), needed]
		item = item.get_next_in_tree()
	# Percent text plus the 56 px bar and three 6 px margins.
	var text_width := font.get_string_size("100.0%", HORIZONTAL_ALIGNMENT_LEFT, -1, font_size).x
	var percent_needed := text_width + 74.0 * EditorInterface.get_editor_scale() + insets
	for column: int in [2, 4]:
		if tree.get_column_width(column) < percent_needed:
			return "percent column %d is %d px wide, needs %d px for text and bar" % [
					column, tree.get_column_width(column), percent_needed]
	return ""


## Dragging a grip right narrows its column, dragging left widens it (when the
## Source column has room to give).
static func verify_grip_drag(tree: Tree) -> String:
	var grips: Array[Control] = []
	for child: Node in tree.get_children():
		if child is Control:
			grips.append(child as Control)
	if grips.size() != 4:
		return "expected 4 column grips on the header, found %d" % grips.size()
	if grips[0].size.y < tree.size.y - 1.0:
		return "the grips must reach over the whole table: %d px high, tree is %d px" % [grips[0].size.y, tree.size.y]
	var border := tree.get_theme_stylebox("panel").get_offset().x
	for index in range(grips.size()):
		border += tree.get_column_width(index)
		var center := grips[index].position.x + grips[index].size.x / 2.0
		if absf(center - border) > 1.0:
			return "grip %d is centered at %d px, the column border is at %d px" % [index, center, border]
	var before := tree.get_column_width(1)
	var narrowed := drag_grip(grips[0], 10.0)
	if narrowed != before - 10:
		return "dragging the Lines grip 10 px right should narrow the column from %d to %d, got %d" % [
				before, before - 10, narrowed]
	var room := tree.size.x - 160.0 * EditorInterface.get_editor_scale()
	for column in range(1, 5):
		room -= tree.get_column_width(column)
	if room >= 20.0:
		var widened := drag_grip(grips[0], -20.0)
		if widened != narrowed + 20:
			return "dragging the Lines grip 20 px left should widen the column from %d to %d, got %d" % [
					narrowed, narrowed + 20, widened]
	return ""
