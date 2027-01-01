# Run with a real GL context: godot --rendering-method gl_compatibility --script <this file>
extends SceneTree


class ErrorMonitor extends Logger:
	var failed := false

	func _log_error(_function, _file, _line, _code, _rationale, _editor_notify, error_type, _backtraces):
		if error_type != ERROR_TYPE_WARNING:
			failed = true


func _initialize() -> void:
	if DisplayServer.get_name() == "headless" or RenderingServer.get_current_rendering_method() != "gl_compatibility":
		push_error("This test requires the Compatibility renderer.")
		quit(1)
		return

	var mask := Texture2DArray.new()
	var image := Image.create_empty(4, 4, false, Image.FORMAT_R8)
	if mask.create_from_images([image]) != OK:
		quit(1)
		return

	var monitor := ErrorMonitor.new()
	OS.add_logger(monitor)
	var data := LightmapGIData.new()
	for enabled in [false, true, false, false, true]:
		var textures: Array[TextureLayered] = []
		if enabled:
			textures.append(mask)
		data.set_shadowmask_textures(textures)
		if data.get_shadowmask_textures() != textures:
			push_error("Unexpected shadowmask textures.")
	RenderingServer.force_sync()
	OS.remove_logger(monitor)
	quit(1 if monitor.failed else 0)
