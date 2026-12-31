extends Node

var script_probe: RefCounted


func _ready() -> void:
	# Keep the last reference on the scene until shutdown, including direct destroy.
	var script := GDScript.new()
	script.source_code = """extends RefCounted

func _notification(what: int) -> void:
	if what == NOTIFICATION_PREDELETE:
		print("LIBGODOT_SCRIPT_PREDELETE")
"""
	if script.reload() != OK:
		push_error("Could not compile the lifecycle script")
		return
	script_probe = script.new()
	if script_probe == null or script_probe.get_script() != script:
		push_error("Could not attach the lifecycle script")
		return

	# A stale parser RID can silently produce empty geometry on the next run.
	var polygon := Polygon2D.new()
	polygon.polygon = PackedVector2Array([Vector2.ZERO, Vector2(100, 0), Vector2(0, 100)])
	add_child(polygon)
	var geometry_2d := NavigationMeshSourceGeometryData2D.new()
	var nav_2d := NavigationPolygon.new()
	nav_2d.parsed_geometry_type = NavigationPolygon.PARSED_GEOMETRY_MESH_INSTANCES
	NavigationServer2D.parse_source_geometry_data(nav_2d, geometry_2d, polygon)
	if geometry_2d.get_obstruction_outlines().size() != 1:
		push_error("Expected one Polygon2D outline")
		return

	var body := StaticBody3D.new()
	var collision := CollisionShape3D.new()
	collision.shape = BoxShape3D.new()
	body.add_child(collision)
	add_child(body)
	var geometry_3d := NavigationMeshSourceGeometryData3D.new()
	var nav_3d := NavigationMesh.new()
	nav_3d.geometry_parsed_geometry_type = NavigationMesh.PARSED_GEOMETRY_STATIC_COLLIDERS
	NavigationServer3D.parse_source_geometry_data(nav_3d, geometry_3d, body)
	if geometry_3d.get_vertices().is_empty():
		push_error("Missing StaticBody3D geometry")
		return

	# Exercise resolver shutdown when the host stops immediately after a frame.
	for index in range(IP.RESOLVER_MAX_QUERIES):
		if IP.resolve_hostname_queue_item("localhost") == IP.RESOLVER_INVALID_ID:
			push_error("Unable to queue localhost lookup")
			return
	print("LIBGODOT_SCENE_READY")
