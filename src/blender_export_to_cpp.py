import bpy
import os
import re
from mathutils import Matrix

# ================= CONFIG =================
ARMATURE_NAME = "SkeletonArmature"
BONE_ORDER = [
    "Pelvis", "Spine", "Skull", "Jaw",
    "UpperArm_L", "Forearm_L",
    "UpperArm_R", "Forearm_R",
    "Thigh_L", "Shin_L",
    "Thigh_R", "Shin_R",
]
# Change OUT_DIR to your C++ project folder if desired
OUT_DIR = os.path.dirname(bpy.data.filepath) if bpy.data.filepath else os.getcwd()
SAMPLE_STEP = 1  # 1 = every frame (smoothest), 2 = half size
# ==========================================

# Pure rotation (det = +1): Blender (X left, Y back, Z up) -> Game (X left, Y up, Z forward)
C = Matrix((
    (1.0,  0.0, 0.0, 0.0),
    (0.0,  0.0, 1.0, 0.0),
    (0.0, -1.0, 0.0, 0.0),
    (0.0,  0.0, 0.0, 1.0),
))
C_INV = C.transposed()


def sanitize_ident(name):
    s = re.sub(r"[^A-Za-z0-9]+", "_", name).strip("_").upper()
    return s if s else "CLIP"


def assign_action(arm_obj, act):
    if arm_obj.animation_data is None:
        arm_obj.animation_data_create()
    arm_obj.animation_data.action = act
    if hasattr(act, "slots") and hasattr(arm_obj.animation_data, "action_slot"):
        slot = None
        for s in act.slots:
            if s.target_id_type in ('OBJECT', 'UNSPECIFIED'):
                slot = s
                break
        if slot is None and len(act.slots) > 0:
            slot = act.slots[0]
        if slot is None:
            slot = act.slots.new(id_type='OBJECT', name=arm_obj.name)
        arm_obj.animation_data.action_slot = slot


def export_bone_meshes(arm_obj, arm_rest_inv):
    bone_meshes = {b: ([], []) for b in BONE_ORDER}  # (verts, indices)
    depsgraph = bpy.context.evaluated_depsgraph_get()

    for obj in bpy.data.objects:
        if obj.type != 'MESH' or obj.parent != arm_obj or obj.parent_type != 'BONE':
            continue
        bname = obj.parent_bone
        if bname not in bone_meshes:
            continue

        verts_out, idx_out = bone_meshes[bname]
        v_map = {}

        m_bone_rest_inv = arm_obj.data.bones[bname].matrix_local.inverted()
        obj_eval = obj.evaluated_get(depsgraph)
        mesh = obj_eval.to_mesh()

        try:
            mesh.calc_loop_triangles()
            n_loops = len(mesh.loops)

            use_corner_normals = (
                hasattr(mesh, "corner_normals") and len(mesh.corner_normals) == n_loops
            )
            if not use_corner_normals and hasattr(mesh, "calc_normals_split"):
                mesh.calc_normals_split()

            uv_data = (
                mesh.uv_layers.active.data
                if mesh.uv_layers.active and len(mesh.uv_layers.active.data) == n_loops
                else None
            )
            m_to_local_game = C @ m_bone_rest_inv @ arm_rest_inv @ obj_eval.matrix_world
            n_mat = m_to_local_game.to_3x3().inverted().transposed()
            flip_winding = m_to_local_game.to_3x3().determinant() < 0.0

            for tri in mesh.loop_triangles:
                tri_indices = []
                for li in tri.loops:
                    vi = mesh.loops[li].vertex_index
                    p = m_to_local_game @ mesh.vertices[vi].co
                    raw_n = mesh.corner_normals[li].vector if use_corner_normals else mesh.loops[li].normal
                    if not (1e-6 < raw_n.length < 1e6):
                        raw_n = mesh.vertices[vi].normal
                    if not (1e-6 < raw_n.length < 1e6):
                        raw_n = tri.normal
                    n = n_mat @ raw_n
                    if 1e-6 < n.length < 1e6:
                        n = n.normalized()
                    else:
                        n = (0.0, 1.0, 0.0)
                    if uv_data is not None:
                        uv = uv_data[li].uv
                        u, v = uv.x, 1.0 - uv.y
                    else:
                        u, v = 0.0, 0.0

                    key = (
                        round(p.x, 5), round(p.y, 5), round(p.z, 5),
                        round(n.x, 4), round(n.y, 4), round(n.z, 4),
                        round(u, 4), round(v, 4),
                    )
                    idx = v_map.get(key)
                    if idx is None:
                        idx = len(verts_out)
                        v_map[key] = idx
                        verts_out.append((p.x, p.y, p.z, n.x, n.y, n.z, u, v))
                    tri_indices.append(idx)

                if flip_winding:
                    idx_out.extend((tri_indices[0], tri_indices[2], tri_indices[1]))
                else:
                    idx_out.extend(tri_indices)
        finally:
            obj_eval.to_mesh_clear()

    return bone_meshes


def export_actions(arm_obj, arm_rest_inv, scene):
    fps = float(scene.render.fps) / float(scene.render.fps_base)
    clips = []

    for act in sorted(bpy.data.actions, key=lambda a: a.name):
        if act.name.startswith("_"):
            continue
        f0 = int(round(act.frame_range[0]))
        f1 = int(round(act.frame_range[1]))
        if f1 < f0:
            continue

        assign_action(arm_obj, act)
        lower = act.name.lower()
        looping = not any(k in lower for k in ("hit", "hurt", "attack", "death", "die", "recoil", "stun"))

        frame_nums = list(range(f0, f1 + 1, max(1, SAMPLE_STEP)))
        if not looping and frame_nums[-1] != f1:
            frame_nums.append(f1)

        frames_data = []
        prev_rots = [None] * len(BONE_ORDER)

        for fr in frame_nums:
            scene.frame_set(fr)
            depsgraph = bpy.context.evaluated_depsgraph_get()
            arm_eval = arm_obj.evaluated_get(depsgraph)
            arm_world = arm_eval.matrix_world

            pose_row = []
            for bi, bname in enumerate(BONE_ORDER):
                pb_eval = arm_eval.pose.bones[bname]
                m_game = C @ (arm_rest_inv @ arm_world @ pb_eval.matrix) @ C_INV
                loc, rot, _ = m_game.decompose()
                rot.normalize()
                if prev_rots[bi] is not None and prev_rots[bi].dot(rot) < 0.0:
                    rot = -rot
                prev_rots[bi] = rot.copy()
                pose_row.append((loc.x, loc.y, loc.z, rot.w, rot.x, rot.y, rot.z))
            frames_data.append(pose_row)

        # Drop duplicate closing frame on seamless loops so wrapping has no stutter
        if looping and len(frames_data) >= 2:
            max_pos = 0.0
            min_dot = 1.0
            for bi in range(len(BONE_ORDER)):
                a, b = frames_data[0][bi], frames_data[-1][bi]
                dp = max(abs(a[0] - b[0]), abs(a[1] - b[1]), abs(a[2] - b[2]))
                dot = abs(a[3]*b[3] + a[4]*b[4] + a[5]*b[5] + a[6]*b[6])
                max_pos = max(max_pos, dp)
                min_dot = min(min_dot, dot)
            if max_pos < 1e-3 and min_dot > 0.9999:
                frames_data.pop()

        if looping:
            duration = (len(frames_data) * SAMPLE_STEP) / max(fps, 1e-3)
        else:
            duration = max(1, (f1 - f0)) / max(fps, 1e-3)

        clips.append({
            "name": act.name,
            "ident": f"SKEL_ANIM_{sanitize_ident(act.name)}",
            "fps": fps,
            "duration": duration,
            "looping": looping,
            "frames": frames_data,
        })
        print(f"[EXPORT] Action '{act.name}': {len(frames_data)} keys, {duration:.2f}s, looping={looping}")

    return clips


def write_cpp(out_dir, bone_meshes, clips):
    os.makedirs(out_dir, exist_ok=True)
    h_path = os.path.join(out_dir, "SkeletonAnimData.h")
    cpp_path = os.path.join(out_dir, "SkeletonAnimData.cpp")

    with open(h_path, "w", encoding="utf-8") as f:
        f.write("#pragma once\n\n")
        f.write('#include "GameTypes.h"\n')
        f.write('#include "ProceduralMeshes.h"\n')
        f.write("#include <array>\n#include <cmath>\n#include <algorithm>\n#include <cstring>\n")
        f.write("#include <glm/gtc/matrix_transform.hpp>\n")
        f.write("#include <glm/gtc/quaternion.hpp>\n\n")
        f.write("namespace fk {\n\n")
        f.write(f"constexpr uint32_t SKEL_BONE_COUNT = {len(BONE_ORDER)};\n\n")
        f.write("struct SkelBoneKey {\n    glm::vec3 pos;\n    glm::quat rot; // (w, x, y, z)\n};\n\n")
        f.write("struct SkelAnimClip {\n")
        f.write("    const char* name;\n    float duration;\n    float fps;\n")
        f.write("    uint32_t frameCount;\n    bool looping;\n    const SkelBoneKey* keys; // frame-major\n};\n\n")
        f.write("void populateSkeletonMeshes(ProceduralMeshSet& set);\n\n")
        for c in clips:
            f.write(f"extern const SkelAnimClip {c['ident']};\n")
        f.write(f"\nextern const SkelAnimClip* const SKEL_ALL_CLIPS[{max(1, len(clips))}];\n")
        f.write(f"constexpr size_t SKEL_CLIP_COUNT = {len(clips)};\n\n")
        f.write("""inline const SkelAnimClip* findSkeletonClip(const char* name) {
    for (size_t i = 0; i < SKEL_CLIP_COUNT; ++i) {
        if (SKEL_ALL_CLIPS[i] && std::strcmp(SKEL_ALL_CLIPS[i]->name, name) == 0)
            return SKEL_ALL_CLIPS[i];
    }
    return SKEL_ALL_CLIPS[0];
}

inline void sampleSkeletonClip(
    const SkelAnimClip& clip,
    float normalizedTime,
    std::array<SkelBoneKey, SKEL_BONE_COUNT>& outPose)
{
    if (clip.frameCount == 0 || !clip.keys) return;
    if (clip.frameCount == 1) {
        for (uint32_t b = 0; b < SKEL_BONE_COUNT; ++b) outPose[b] = clip.keys[b];
        return;
    }
    float t = clip.looping
        ? (normalizedTime - std::floor(normalizedTime))
        : glm::clamp(normalizedTime, 0.0f, 1.0f);
    float fPos = clip.looping
        ? (t * static_cast<float>(clip.frameCount))
        : (t * static_cast<float>(clip.frameCount - 1));
    uint32_t f0 = static_cast<uint32_t>(std::floor(fPos));
    float alpha = fPos - static_cast<float>(f0);
    uint32_t f1;
    if (clip.looping) {
        f0 %= clip.frameCount;
        f1 = (f0 + 1) % clip.frameCount;
    } else {
        f0 = std::min(f0, clip.frameCount - 1);
        f1 = std::min(f0 + 1, clip.frameCount - 1);
    }
    const SkelBoneKey* r0 = clip.keys + f0 * SKEL_BONE_COUNT;
    const SkelBoneKey* r1 = clip.keys + f1 * SKEL_BONE_COUNT;
    for (uint32_t b = 0; b < SKEL_BONE_COUNT; ++b) {
        glm::quat q0 = r0[b].rot, q1 = r1[b].rot;
        if (glm::dot(q0, q1) < 0.0f) q1 = -q1;
        outPose[b].pos = glm::mix(r0[b].pos, r1[b].pos, alpha);
        outPose[b].rot = glm::normalize(glm::slerp(q0, q1, alpha));
    }
}

inline void blendSkeletonPoses(
    const std::array<SkelBoneKey, SKEL_BONE_COUNT>& a,
    const std::array<SkelBoneKey, SKEL_BONE_COUNT>& b,
    float weight,
    std::array<SkelBoneKey, SKEL_BONE_COUNT>& outPose)
{
    weight = glm::clamp(weight, 0.0f, 1.0f);
    for (uint32_t i = 0; i < SKEL_BONE_COUNT; ++i) {
        glm::quat qa = a[i].rot, qb = b[i].rot;
        if (glm::dot(qa, qb) < 0.0f) qb = -qb;
        outPose[i].pos = glm::mix(a[i].pos, b[i].pos, weight);
        outPose[i].rot = glm::normalize(glm::slerp(qa, qb, weight));
    }
}

inline glm::mat4 skelBoneMatrix(const SkelBoneKey& k) {
    return glm::translate(glm::mat4(1.0f), k.pos) * glm::mat4_cast(glm::normalize(k.rot));
}

} // namespace fk
""")

    with open(cpp_path, "w", encoding="utf-8") as f:
        f.write('#include "SkeletonAnimData.h"\n\n')
        f.write("namespace fk {\n\nnamespace {\n\n")

        for bname in BONE_ORDER:
            verts, inds = bone_meshes[bname]
            ident = sanitize_ident(bname)
            f.write(f"const Vertex SKEL_VERTS_{ident}[] = {{\n")
            for px, py, pz, nx, ny, nz, u, v in verts:
                f.write(f"    {{{{{px:.5f}f,{py:.5f}f,{pz:.5f}f}},{{{nx:.4f}f,{ny:.4f}f,{nz:.4f}f}},{{{u:.4f}f,{v:.4f}f}},{{1.0f,0.0f,0.0f,1.0f}}}},\n")
            if not verts:
                f.write("    {{0,0,0},{0,1,0},{0,0},{1,0,0,1}},\n")
            f.write("};\n")

            f.write(f"const uint32_t SKEL_INDS_{ident}[] = {{\n    ")
            for k, idx in enumerate(inds):
                f.write(f"{idx},")
                if (k + 1) % 18 == 0:
                    f.write("\n    ")
            if not inds:
                f.write("0,0,0,")
            f.write("\n};\n\n")
            print(f"[EXPORT] Bone '{bname}': {len(verts)} verts, {len(inds)//3} tris")

        for c in clips:
            f.write(f"const SkelBoneKey {c['ident']}_KEYS[] = {{\n")
            for fi, row in enumerate(c["frames"]):
                f.write(f"    // frame {fi}\n")
                for px, py, pz, qw, qx, qy, qz in row:
                    f.write(f"    {{{{{px:.5f}f,{py:.5f}f,{pz:.5f}f}},{{{qw:.5f}f,{qx:.5f}f,{qy:.5f}f,{qz:.5f}f}}}},\n")
            f.write("};\n\n")

        f.write("} // namespace\n\n")

        f.write("void populateSkeletonMeshes(ProceduralMeshSet& set) {\n")
        for bi, bname in enumerate(BONE_ORDER):
            ident = sanitize_ident(bname)
            f.write(f"    {{\n        MeshData& m = set.meshes[MESH_SKEL_PELVIS + {bi}];\n")
            f.write(f"        m.vertices.assign(SKEL_VERTS_{ident}, SKEL_VERTS_{ident} + sizeof(SKEL_VERTS_{ident}) / sizeof(Vertex));\n")
            f.write(f"        m.indices.assign(SKEL_INDS_{ident}, SKEL_INDS_{ident} + sizeof(SKEL_INDS_{ident}) / sizeof(uint32_t));\n")
            f.write(f"    }}\n")
        f.write("}\n\n")

        for c in clips:
            f.write(
                f'const SkelAnimClip {c["ident"]} = {{ "{c["name"]}", '
                f'{c["duration"]:.5f}f, {c["fps"]:.3f}f, {len(c["frames"])}u, '
                f'{"true" if c["looping"] else "false"}, {c["ident"]}_KEYS }};\n'
            )

        f.write(f"\nconst SkelAnimClip* const SKEL_ALL_CLIPS[{max(1, len(clips))}] = {{\n")
        for c in clips:
            f.write(f"    &{c['ident']},\n")
        if not clips:
            f.write("    nullptr,\n")
        f.write("};\n\n} // namespace fk\n")

    print(f"[OK] Wrote:\n  {h_path}\n  {cpp_path}")


def main():
    arm_obj = bpy.data.objects.get(ARMATURE_NAME)
    if arm_obj is None or arm_obj.type != 'ARMATURE':
        raise RuntimeError(f"Armature '{ARMATURE_NAME}' not found.")

    scene = bpy.context.scene
    orig_frame = scene.frame_current
    orig_pose = arm_obj.data.pose_position
    orig_anim = arm_obj.animation_data
    orig_action = orig_anim.action if orig_anim else None
    orig_slot = getattr(orig_anim, "action_slot", None) if orig_anim else None
    orig_nla = orig_anim.use_nla if orig_anim else False

    try:
        # 1) Measure rest pose cleanly
        arm_obj.data.pose_position = 'REST'
        bpy.context.view_layer.update()
        arm_rest_inv = arm_obj.matrix_world.inverted().copy()
        bone_meshes = export_bone_meshes(arm_obj, arm_rest_inv)

        # 2) Sample every action in pose space
        arm_obj.data.pose_position = 'POSE'
        if arm_obj.animation_data:
            arm_obj.animation_data.use_nla = False
        bpy.context.view_layer.update()
        clips = export_actions(arm_obj, arm_rest_inv, scene)

        write_cpp(OUT_DIR, bone_meshes, clips)
    finally:
        arm_obj.data.pose_position = orig_pose
        if arm_obj.animation_data:
            arm_obj.animation_data.use_nla = orig_nla
            arm_obj.animation_data.action = orig_action
            if orig_slot is not None and hasattr(arm_obj.animation_data, "action_slot"):
                arm_obj.animation_data.action_slot = orig_slot
        scene.frame_set(orig_frame)
        bpy.context.view_layer.update()


if __name__ == "__main__":
    main()
