# Run with --rendering-method mobile --rendering-driver metal --script <this file>.
extends SceneTree


class FenceMonitor extends Logger:
	var failed := false

	func _log_error(_function, _file, _line, code, _rationale, _editor_notify, error_type, _backtraces):
		if error_type != ERROR_TYPE_WARNING or code == "Never signaled fence.":
			failed = true


func _initialize() -> void:
	if RenderingServer.get_current_rendering_driver_name() != "metal":
		push_error("This test requires Metal.")
		quit(1)
		return

	var monitor := FenceMonitor.new()
	OS.add_logger(monitor)
	var success := await _test_devices()
	OS.remove_logger(monitor)
	quit(0 if success and not monitor.failed else 1)


func _test_devices() -> bool:
	# Finalizing an unused device submits an empty frame and waits on its fence.
	var unused := RenderingServer.create_local_rendering_device()
	if unused == null:
		return false
	unused.free()

	var device := RenderingServer.create_local_rendering_device()
	if device == null:
		return false
	var expected := PackedByteArray([1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16])
	var source := device.storage_buffer_create(expected.size(), expected)
	var destination := device.storage_buffer_create(expected.size())
	# Reuse the same fence for both GPU work and empty submissions.
	for i in 6:
		if i % 2 == 0:
			device.buffer_copy(source, destination, 0, 0, expected.size())
		device.submit()
		device.sync()
		await RenderingServer.frame_post_draw
	var actual := device.buffer_get_data(destination)
	device.free_rid(destination)
	device.free_rid(source)
	device.free()
	if actual != expected:
		push_error("Metal buffer readback mismatch.")
		return false
	return true
