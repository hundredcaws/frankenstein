
import bpy
import bmesh
import math
import os
from mathutils import Vector, Matrix, Euler

# Output .blend path (change if you want)
SAVE_BLEND_PATH = os.path.abspath("skeleton.blend")

# Bone definitions in strict topological order (parents before children)
# Blender space: +Z up, -Y forward, +X character's left, feet at Z=0
# (name, parent, head, tail, align_roll_vec)
BONE_DEFS = [
    ("Pelvis",     None,         (0.00,  0.00, 0.86), (0.00,  0.00, 1.02), (0.0, -1.0,  0.0)),
    ("Spine",      "Pelvis",     (0.00,  0.00, 1.02), (0.00,  0.00, 1.48), (0.0, -1.0,  0.0)),
    ("Skull",      "Spine",      (0.00,  0.00, 1.48), (0.00,  0.00, 1.80), (0.0, -1.0,  0.0)),
    ("Jaw",        "Skull",      (0.00, -0.02, 1.54), (0.00, -0.14, 1.54), (0.0,  0.0, -1.0)),
    ("UpperArm_L", "Spine",      (0.24,  0.00, 1.42), (0.24,  0.00, 1.12), (0.0,  1.0,  0.0)),
    ("Forearm_L",  "UpperArm_L", (0.24,  0.00, 1.12), (0.24,  0.00, 0.82), (0.0,  1.0,  0.0)),
    ("UpperArm_R", "Spine",      (-0.24, 0.00, 1.42), (-0.24, 0.00, 1.12), (0.0,  1.0,  0.0)),
    ("Forearm_R",  "UpperArm_R", (-0.24, 0.00, 1.12), (-0.24, 0.00, 0.82), (0.0,  1.0,  0.0)),
    ("Thigh_L",    "Pelvis",     (0.12,  0.00, 0.86), (0.12,  0.00, 0.44), (0.0,  1.0,  0.0)),
    ("Shin_L",     "Thigh_L",    (0.12,  0.00, 0.44), (0.12,  0.00, 0.00), (0.0,  1.0,  0.0)),
    ("Thigh_R",    "Pelvis",     (-0.12, 0.00, 0.86), (-0.12, 0.00, 0.44), (0.0,  1.0,  0.0)),
    ("Shin_R",     "Thigh_R",    (-0.12, 0.00, 0.44), (-0.12, 0.00, 0.00), (0.0,  1.0,  0.0)),
]


def add_box(bm, center, size, rot_deg=(0.0, 0.0, 0.0)):
    rot = Euler(tuple(math.radians(a) for a in rot_deg), 'XYZ').to_matrix().to_4x4()
    scl = Matrix.Diagonal((size[0], size[1], size[2], 1.0))
    mat = Matrix.Translation(Vector(center)) @ rot @ scl
    bmesh.ops.create_cube(bm, size=1.0, matrix=mat)


def add_sphere(bm, center, radii, segs=10, rings=7, rot_deg=(0.0, 0.0, 0.0)):
    rot = Euler(tuple(math.radians(a) for a in rot_deg), 'XYZ').to_matrix().to_4x4()
    scl = Matrix.Diagonal((radii[0], radii[1], radii[2], 1.0))
    mat = Matrix.Translation(Vector(center)) @ rot @ scl
    bmesh.ops.create_uvsphere(bm, u_segments=segs, v_segments=rings, radius=1.0, matrix=mat)


def add_limb(bm, p0, p1, r0, r1, segs=7):
    v0, v1 = Vector(p0), Vector(p1)
    d = v1 - v0
    length = d.length
    if length < 1e-5:
        return
    mid = (v0 + v1) * 0.5
    q = Vector((0.0, 0.0, 1.0)).rotation_difference(d.normalized())
    mat = Matrix.Translation(mid) @ q.to_matrix().to_4x4()
    bmesh.ops.create_cone(
        bm, cap_ends=True, cap_tris=False,
        segments=segs, radius1=r0, radius2=r1, depth=length, matrix=mat
    )


def add_rib_ring(bm, z, rx, ry, r_tube, maj=16, min_s=6, tilt=0.028):
    verts = []
    for i in range(maj):
        a = (i / maj) * math.tau
        ca, sa = math.cos(a), math.sin(a)
        center = Vector((rx * ca, ry * sa, z + tilt * sa))
        tangent = Vector((-rx * sa, ry * ca, tilt * ca)).normalized()
        rad_dir = Vector((ca, sa, 0.0)).normalized()
        binorm = tangent.cross(rad_dir).normalized()
        rad_dir = binorm.cross(tangent).normalized()
        ring = []
        for j in range(min_s):
            b = (j / min_s) * math.tau
            p = center + (rad_dir * math.cos(b) + binorm * math.sin(b)) * r_tube
            ring.append(bm.verts.new(p))
        verts.append(ring)
    for i in range(maj):
        ni = (i + 1) % maj
        for j in range(min_s):
            nj = (j + 1) % min_s
            bm.faces.new((verts[i][j], verts[ni][j], verts[ni][nj], verts[i][nj]))


def assign_box_uvs(bm, scale=2.5):
    uv_layer = bm.loops.layers.uv.verify()
    for f in bm.faces:
        n = f.normal
        ax, ay, az = abs(n.x), abs(n.y), abs(n.z)
        for loop in f.loops:
            co = loop.vert.co
            if az >= ax and az >= ay:
                loop[uv_layer].uv = (co.x * scale, co.y * scale)
            elif ax >= ay:
                loop[uv_layer].uv = (co.y * scale, co.z * scale)
            else:
                loop[uv_layer].uv = (co.x * scale, co.z * scale)


def make_bone_material():
    mat = bpy.data.materials.new("BoneMat")
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    if bsdf:
        bsdf.inputs["Base Color"].default_value = (0.76, 0.70, 0.56, 1.0)
        bsdf.inputs["Roughness"].default_value = 0.72
    return mat


def create_part_mesh(name, bone_name, arm_obj, bone_mat, build_fn):
    bm = bmesh.new()
    build_fn(bm)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    assign_box_uvs(bm)

    mesh = bpy.data.meshes.new(name + "_Mesh")
    bm.to_mesh(mesh)
    bm.free()

    mesh.polygons.foreach_set("use_smooth", [True] * len(mesh.polygons))
    mesh.update()

    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    obj.data.materials.append(bone_mat)

    # Parent cleanly to bone head/tail while keeping world-space rest vertices in place
    obj.parent = arm_obj
    obj.parent_type = 'BONE'
    obj.parent_bone = bone_name
    bone = arm_obj.data.bones[bone_name]
    tail_offset = Matrix.Translation((0.0, bone.length, 0.0))
    obj.matrix_parent_inverse = (arm_obj.matrix_world @ bone.matrix_local @ tail_offset).inverted()
    obj.matrix_basis = Matrix.Identity(4)
    return obj


def build_pelvis(bm):
    add_box(bm, (0.0, 0.01, 0.90), (0.28, 0.14, 0.11))
    add_sphere(bm, (-0.13, 0.00, 0.93), (0.075, 0.095, 0.075), 10, 6, (0, 22, 0))
    add_sphere(bm, ( 0.13, 0.00, 0.93), (0.075, 0.095, 0.075), 10, 6, (0, -22, 0))
    add_sphere(bm, (-0.12, 0.00, 0.855), (0.048, 0.048, 0.048), 8, 6)
    add_sphere(bm, ( 0.12, 0.00, 0.855), (0.048, 0.048, 0.048), 8, 6)
    add_limb(bm, (0.0, 0.04, 0.95), (0.0, 0.06, 0.81), 0.058, 0.025, 7)


def build_spine(bm):
    # Spine vertebrae
    for i in range(6):
        z = 0.99 + i * 0.082
        add_sphere(bm, (0.0, 0.045, z), (0.036, 0.036, 0.034), 8, 5)
        add_box(bm, (0.0, 0.082, z), (0.024, 0.040, 0.036))
    # Ribcage
    for z, rx, ry in [(1.14, 0.145, 0.105), (1.22, 0.168, 0.118), (1.30, 0.172, 0.120), (1.38, 0.148, 0.102)]:
        add_rib_ring(bm, z, rx, ry, 0.021, maj=16, min_s=6, tilt=0.026)
    # Sternum
    add_box(bm, (0.0, -0.112, 1.285), (0.055, 0.028, 0.235))
    # Clavicles & shoulder sockets
    for s in (-1.0, 1.0):
        add_limb(bm, (s * 0.03, -0.09, 1.40), (s * 0.24, 0.0, 1.42), 0.024, 0.022, 6)
        add_sphere(bm, (s * 0.24, 0.0, 1.42), (0.046, 0.046, 0.046), 8, 6)
        add_box(bm, (s * 0.12, 0.075, 1.35), (0.11, 0.022, 0.15), (10, s * -12, 0))


def build_skull(bm):
    # Neck
    add_limb(bm, (0.0, 0.02, 1.45), (0.0, 0.015, 1.56), 0.034, 0.032, 7)
    # Cranium
    add_sphere(bm, (0.0, 0.02, 1.67), (0.135, 0.162, 0.135), 14, 10)
    # Recessed face wall (creates real shadow cavities under brow)
    add_box(bm, (0.0, -0.090, 1.625), (0.165, 0.055, 0.12))
    # Heavy brow ridge
    add_box(bm, (0.0, -0.125, 1.692), (0.20, 0.062, 0.044))
    # Nasal bridge & temple walls
    add_box(bm, (0.0, -0.132, 1.640), (0.034, 0.045, 0.070))
    for s in (-1.0, 1.0):
        add_box(bm, (s * 0.108, -0.112, 1.642), (0.032, 0.050, 0.082))
        add_sphere(bm, (s * 0.082, -0.112, 1.592), (0.046, 0.046, 0.036), 8, 6)
    # Upper jaw arch & teeth
    add_box(bm, (0.0, -0.098, 1.562), (0.115, 0.082, 0.050))
    for i in range(-2, 3):
        add_box(bm, (i * 0.022, -0.132, 1.530), (0.016, 0.016, 0.022))


def build_jaw(bm):
    for s in (-1.0, 1.0):
        add_limb(bm, (s * 0.075, -0.02, 1.545), (s * 0.064, -0.065, 1.490), 0.020, 0.019, 6)
        add_limb(bm, (s * 0.064, -0.065, 1.490), (s * 0.022, -0.130, 1.482), 0.020, 0.022, 6)
    add_box(bm, (0.0, -0.125, 1.485), (0.086, 0.044, 0.044))
    for i in range(-2, 3):
        add_box(bm, (i * 0.019, -0.132, 1.512), (0.014, 0.015, 0.018))


def build_upper_arm(bm, s):
    x = s * 0.24
    add_limb(bm, (x, 0.0, 1.41), (x, 0.0, 1.13), 0.032, 0.026, 7)
    add_sphere(bm, (x, 0.0, 1.12), (0.036, 0.034, 0.034), 8, 6)


def build_forearm(bm, s):
    x = s * 0.24
    # Ulna + radius
    add_limb(bm, (x - s * 0.014, 0.008, 1.11), (x - s * 0.012, 0.004, 0.86), 0.018, 0.015, 6)
    add_limb(bm, (x + s * 0.014, -0.008, 1.11), (x + s * 0.012, -0.004, 0.86), 0.016, 0.015, 6)
    # Palm + skeletal fingers
    add_box(bm, (x, -0.005, 0.835), (0.052, 0.028, 0.062))
    for i in range(4):
        fx = x + (i - 1.5) * 0.016
        add_limb(bm, (fx, -0.008, 0.805), (fx + (i - 1.5) * 0.005, -0.026, 0.745), 0.007, 0.005, 5)


def build_thigh(bm, s):
    x = s * 0.12
    add_limb(bm, (x, 0.0, 0.85), (x, 0.0, 0.45), 0.042, 0.034, 7)
    add_sphere(bm, (x, -0.022, 0.44), (0.038, 0.034, 0.040), 8, 6)


def build_shin(bm, s):
    x = s * 0.12
    # Tibia + fibula
    add_limb(bm, (x, 0.0, 0.43), (x, 0.0, 0.055), 0.034, 0.026, 7)
    add_limb(bm, (x + s * 0.028, 0.01, 0.40), (x + s * 0.026, 0.01, 0.055), 0.014, 0.012, 5)
    add_sphere(bm, (x, 0.0, 0.05), (0.034, 0.034, 0.032), 8, 5)
    # Foot & toes resting at Z = 0.0
    add_box(bm, (x, -0.045, 0.024), (0.072, 0.125, 0.048))
    for i in (-1, 0, 1):
        add_limb(bm, (x + i * 0.024, -0.095, 0.018), (x + i * 0.028, -0.165, 0.012), 0.012, 0.008, 5)


def create_and_assign_action(arm_obj, name):
    act = bpy.data.actions.new(name=name)
    act.use_fake_user = True
    if arm_obj.animation_data is None:
        arm_obj.animation_data_create()
    arm_obj.animation_data.action = act
    # Blender 4.4+ / 5.x Slotted Actions support
    if hasattr(act, "slots") and hasattr(arm_obj.animation_data, "action_slot"):
        slot = act.slots.new(id_type='OBJECT', name=arm_obj.name) if len(act.slots) == 0 else act.slots[0]
        arm_obj.animation_data.action_slot = slot
    return act


def reset_pose(arm_obj):
    for pb in arm_obj.pose.bones:
        pb.rotation_mode = 'XYZ'
        pb.location = Vector((0.0, 0.0, 0.0))
        pb.rotation_euler = Euler((0.0, 0.0, 0.0), 'XYZ')
        pb.scale = Vector((1.0, 1.0, 1.0))


def key_pose(arm_obj, frame, pelvis_loc=(0.0, 0.0, 0.0), rots_deg=None):
    bpy.context.scene.frame_set(frame)
    pelvis = arm_obj.pose.bones["Pelvis"]
    pelvis.location = Vector(pelvis_loc)
    pelvis.keyframe_insert(data_path="location", frame=frame)
    rots_deg = rots_deg or {}
    for bname, _, _, _, _ in BONE_DEFS:
        pb = arm_obj.pose.bones[bname]
        pb.rotation_mode = 'XYZ'
        deg = rots_deg.get(bname, (0.0, 0.0, 0.0))
        pb.rotation_euler = Euler(tuple(math.radians(a) for a in deg), 'XYZ')
        pb.keyframe_insert(data_path="rotation_euler", frame=frame)


def author_walk(arm_obj):
    create_and_assign_action(arm_obj, "Walk")
    reset_pose(arm_obj)
    # 32-frame seamless loop (frame 33 == frame 1; exporter drops duplicate frame 33 automatically)
    # For vertical bones: +rot_x pitches forward; for hanging bones: -rot_x swings forward, +rot_x swings back
    # For Pelvis location: (side_X, vertical_UP, forward_Z)
    f1 = dict(
        Pelvis=(7, -10, -4), Spine=(14, 15, 4), Skull=(-10, -6, -3), Jaw=(8, 0, 0),
        UpperArm_L=(18, 0, -8),   Forearm_L=(-42, 0, 0),
        UpperArm_R=(-44, 0, 8),   Forearm_R=(-56, 0, 0),
        Thigh_L=(-32, 0, 0),      Shin_L=(10, 0, 0),
        Thigh_R=(26, 0, 0),       Shin_R=(18, 0, 0),
    )
    f17 = dict(
        Pelvis=(7, 10, 4), Spine=(14, -15, -4), Skull=(-10, 6, 3), Jaw=(10, 0, 0),
        UpperArm_R=(18, 0, 8),    Forearm_R=(-42, 0, 0),
        UpperArm_L=(-44, 0, -8),  Forearm_L=(-56, 0, 0),
        Thigh_R=(-32, 0, 0),      Shin_R=(10, 0, 0),
        Thigh_L=(26, 0, 0),       Shin_L=(18, 0, 0),
    )
    key_pose(arm_obj, 1,  ( 0.025, -0.040, 0.0), f1)
    key_pose(arm_obj, 5,  ( 0.030, -0.068, 0.0), {
        **f1, "Jaw": (18, 0, 0), "Shin_L": (22, 0, 0), "Shin_R": (36, 0, 0),
    })
    key_pose(arm_obj, 9,  ( 0.000,  0.026, 0.0), dict(
        Pelvis=(4, 0, 3), Spine=(11, 0, -2), Skull=(-5, 3, 0), Jaw=(4, 0, 0),
        UpperArm_L=(-14, 0, -10), Forearm_L=(-46, 0, 0),
        UpperArm_R=(-14, 0, 10),  Forearm_R=(-46, 0, 0),
        Thigh_L=(2, 0, 0),        Shin_L=(8, 0, 0),
        Thigh_R=(-18, 0, 0),      Shin_R=(58, 0, 0),
    ))
    key_pose(arm_obj, 13, (-0.020, -0.010, 0.0), dict(
        Pelvis=(6, 6, 3), Spine=(13, -10, -3), Skull=(-8, 5, 2), Jaw=(12, 0, 0),
        UpperArm_L=(-32, 0, -9),  Forearm_L=(-50, 0, 0),
        UpperArm_R=(6, 0, 9),     Forearm_R=(-44, 0, 0),
        Thigh_L=(18, 0, 0),       Shin_L=(12, 0, 0),
        Thigh_R=(-36, 0, 0),      Shin_R=(28, 0, 0),
    ))
    key_pose(arm_obj, 17, (-0.025, -0.040, 0.0), f17)
    key_pose(arm_obj, 21, (-0.030, -0.068, 0.0), {
        **f17, "Jaw": (20, 0, 0), "Shin_R": (22, 0, 0), "Shin_L": (36, 0, 0),
    })
    key_pose(arm_obj, 25, ( 0.000,  0.026, 0.0), dict(
        Pelvis=(4, 0, -3), Spine=(11, 0, 2), Skull=(-5, -3, 0), Jaw=(5, 0, 0),
        UpperArm_L=(-14, 0, -10), Forearm_L=(-46, 0, 0),
        UpperArm_R=(-14, 0, 10),  Forearm_R=(-46, 0, 0),
        Thigh_R=(2, 0, 0),        Shin_R=(8, 0, 0),
        Thigh_L=(-18, 0, 0),      Shin_L=(58, 0, 0),
    ))
    key_pose(arm_obj, 29, ( 0.020, -0.010, 0.0), dict(
        Pelvis=(6, -6, -3), Spine=(13, 10, 3), Skull=(-8, -5, -2), Jaw=(12, 0, 0),
        UpperArm_R=(-32, 0, 9),   Forearm_R=(-50, 0, 0),
        UpperArm_L=(6, 0, -9),    Forearm_L=(-44, 0, 0),
        Thigh_R=(18, 0, 0),       Shin_R=(12, 0, 0),
        Thigh_L=(-36, 0, 0),      Shin_L=(28, 0, 0),
    ))
    key_pose(arm_obj, 33, ( 0.025, -0.040, 0.0), f1)


def author_idle(arm_obj):
    create_and_assign_action(arm_obj, "Idle")
    reset_pose(arm_obj)
    p1 = dict(
        Pelvis=(2, 0, 0), Spine=(7, 0, 0), Skull=(-4, -10, -4), Jaw=(4, 0, 0),
        UpperArm_L=(-14, 0, -8), Forearm_L=(-32, 0, 0),
        UpperArm_R=(-18, 0, 8),  Forearm_R=(-36, 0, 0),
        Thigh_L=(-4, 0, -3), Shin_L=(8, 0, 0),
        Thigh_R=(4, 0, 3),   Shin_R=(6, 0, 0),
    )
    key_pose(arm_obj, 1,  (0.00,  0.00, 0.0), p1)
    key_pose(arm_obj, 13, (0.018, -0.022, 0.0), {
        **p1, "Spine": (13, 4, 3), "Skull": (-2, 16, 4), "Jaw": (16, 0, 0),
        "UpperArm_L": (-22, 0, -11), "UpperArm_R": (-12, 0, 11),
    })
    key_pose(arm_obj, 25, (0.00,  0.012, 0.0), {
        **p1, "Spine": (5, 0, -2), "Skull": (-8, 12, 3), "Jaw": (3, 0, 0),
    })
    key_pose(arm_obj, 37, (-0.018, -0.020, 0.0), {
        **p1, "Spine": (12, -5, -3), "Skull": (0, -18, -5), "Jaw": (18, 0, 0),
        "UpperArm_L": (-10, 0, -12), "UpperArm_R": (-24, 0, 10),
    })
    key_pose(arm_obj, 49, (0.00,  0.00, 0.0), p1)


def author_hit(arm_obj):
    create_and_assign_action(arm_obj, "Hit")
    reset_pose(arm_obj)
    # Non-looping violent knockback recoil (1..17)
    key_pose(arm_obj, 1, (0.0, 0.0, 0.0), dict(
        Spine=(8, 0, 0), UpperArm_L=(-12, 0, -8), UpperArm_R=(-12, 0, 8),
        Forearm_L=(-36, 0, 0), Forearm_R=(-36, 0, 0),
    ))
    key_pose(arm_obj, 4, (0.0, -0.04, -0.15), dict(
        Pelvis=(-14, -10, 6), Spine=(-34, -16, 8), Skull=(-28, -28, -10), Jaw=(38, 0, 0),
        UpperArm_L=(-36, 0, -56), Forearm_L=(-46, 0, 0),
        UpperArm_R=(-22, 0, 58),  Forearm_R=(-48, 0, 0),
        Thigh_L=(-24, 0, 0),      Shin_L=(30, 0, 0),
        Thigh_R=(18, 0, 0),       Shin_R=(24, 0, 0),
    ))
    key_pose(arm_obj, 10, (-0.03, -0.11, -0.06), dict(
        Pelvis=(10, 8, -5), Spine=(24, 14, -6), Skull=(16, 18, 6), Jaw=(22, 0, 0),
        UpperArm_L=(-16, 0, -28), Forearm_L=(-52, 0, 0),
        UpperArm_R=(-26, 0, 26),  Forearm_R=(-58, 0, 0),
        Thigh_L=(-18, 0, 0),      Shin_L=(36, 0, 0),
        Thigh_R=(-10, 0, 0),      Shin_R=(28, 0, 0),
    ))
    key_pose(arm_obj, 17, (0.0, 0.0, 0.0), dict(
        Spine=(10, 0, 0), Skull=(-4, 0, 0), Jaw=(6, 0, 0),
        UpperArm_L=(-16, 0, -8), Forearm_L=(-42, 0, 0),
        UpperArm_R=(-16, 0, 8),  Forearm_R=(-42, 0, 0),
    ))


def main():
    # Czyścimy scenę bez niszczenia kontekstu Text Editora (działa w GUI i --background)
    if bpy.context.active_object and bpy.context.active_object.mode != 'OBJECT':
        bpy.ops.object.mode_set(mode='OBJECT')
    for obj in list(bpy.data.objects):
        bpy.data.objects.remove(obj, do_unlink=True)
    for act in list(bpy.data.actions):
        if act.name in ("Walk", "Idle", "Hit"):
            bpy.data.actions.remove(act, do_unlink=True)
    for m in list(bpy.data.meshes):
        if m.users == 0:
            bpy.data.meshes.remove(m)
    for a in list(bpy.data.armatures):
        if a.users == 0:
            bpy.data.armatures.remove(a)
    for mat in list(bpy.data.materials):
        if mat.name == "BoneMat" and mat.users == 0:
            bpy.data.materials.remove(mat)

    scene = bpy.context.scene
    scene.render.fps = 24
    scene.frame_start = 1
    scene.frame_end = 32

    # Create Armature
    arm_data = bpy.data.armatures.new("SkeletonArmatureData")
    arm_obj = bpy.data.objects.new("SkeletonArmature", arm_data)
    scene.collection.objects.link(arm_obj)
    bpy.context.view_layer.objects.active = arm_obj
    arm_obj.select_set(True)
    bpy.context.view_layer.update()

    with bpy.context.temp_override(
        active_object=arm_obj,
        object=arm_obj,
        selected_objects=[arm_obj],
        selected_editable_objects=[arm_obj],
    ):
        bpy.ops.object.mode_set(mode='EDIT')
        ebones = arm_data.edit_bones
        for name, parent_name, head, tail, roll_vec in BONE_DEFS:
            eb = ebones.new(name)
            eb.head = Vector(head)
            eb.tail = Vector(tail)
            eb.use_connect = False
            eb.align_roll(Vector(roll_vec))
            if parent_name:
                eb.parent = ebones[parent_name]
        bpy.ops.object.mode_set(mode='OBJECT')

    bpy.ops.object.mode_set(mode='EDIT')
    ebones = arm_data.edit_bones
    for name, parent_name, head, tail, roll_vec in BONE_DEFS:
        eb = ebones.new(name)
        eb.head = Vector(head)
        eb.tail = Vector(tail)
        eb.use_connect = False
        eb.align_roll(Vector(roll_vec))
        if parent_name:
            eb.parent = ebones[parent_name]
    bpy.ops.object.mode_set(mode='OBJECT')

    bone_mat = make_bone_material()

    # Create sculpted rigid meshes attached to each bone
    builders = {
        "Pelvis":     build_pelvis,
        "Spine":      build_spine,
        "Skull":      build_skull,
        "Jaw":        build_jaw,
        "UpperArm_L": lambda bm: build_upper_arm(bm,  1.0),
        "Forearm_L":  lambda bm: build_forearm(bm,    1.0),
        "UpperArm_R": lambda bm: build_upper_arm(bm, -1.0),
        "Forearm_R":  lambda bm: build_forearm(bm,   -1.0),
        "Thigh_L":    lambda bm: build_thigh(bm,      1.0),
        "Shin_L":     lambda bm: build_shin(bm,       1.0),
        "Thigh_R":    lambda bm: build_thigh(bm,     -1.0),
        "Shin_R":     lambda bm: build_shin(bm,      -1.0),
    }
    for bname, fn in builders.items():
        create_part_mesh(f"Part_{bname}", bname, arm_obj, bone_mat, fn)

    # Author Actions
    author_walk(arm_obj)
    author_idle(arm_obj)
    author_hit(arm_obj)

    # Set Walk active so pressing Space plays immediately in Blender
    walk_act = bpy.data.actions["Walk"]
    arm_obj.animation_data.action = walk_act
    if hasattr(walk_act, "slots") and hasattr(arm_obj.animation_data, "action_slot") and len(walk_act.slots) > 0:
        arm_obj.animation_data.action_slot = walk_act.slots[0]
    scene.frame_set(1)

    bpy.ops.wm.save_as_mainfile(filepath=SAVE_BLEND_PATH)
    print(f"[OK] Saved {SAVE_BLEND_PATH} with {len(BONE_DEFS)} bones and actions: {list(bpy.data.actions.keys())}")


if __name__ == "__main__":
    main()
