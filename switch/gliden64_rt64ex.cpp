// JFG frame interpolation for GLideN64 (30 game ticks → 60 presents).
//
// Jet Force Gemini does not emit gEX MATRIXGROUP (opcode 0x64, 2 Gfx). The
// PC port tags each camPush*Mtx with an object ID and the camera-free float
// model (D_800FAAB0); bones are tagged by buffer. Matching is by those IDs,
// not by RDRAM address (the matrix heap is reused every other frame).
//
// Pipeline (same shape as DK64/Goemon NX): each display list is processed
// twice. Pass 1 is the real tick. Pass 2 substitutes a halfway twin per ID
// unless a camera cut, a divergent second pass, or a frame over the 15 ms
// budget drops the in-between. The in-between image is shown one VI before
// the real one. HUD gEX stays the 1-Gfx no-op in gliden64_jfg.cpp.
//
// Color ping-pong: one interpCopy blit saves the real image (claim may
// present it before pass 2). After that, interpSwapColor reattaches slot 0
// instead of four more blits. Restore only ORs CHANGED_* bits whose GL
// state actually differs from the saved start-of-list.
//
// save_state (gSP/gDP/TMEM), per-vertex CRC and per-Gfx FNV run only when
// jfgnx_interp_begin_second_pass can still accept this DL (Frame Rate 60,
// hold_until expired, a previous twin list). Frame Rate 30 also skips the
// matrix maps. Tags rt64_jfg_tag_matrix / bone_buffer stay on every frame.
//
// rcpFast3d types 3/4/5 (clone / refract / blur) are extra DLs of the same
// tick. They draw without swapping matrix maps, updating camera_prev, or
// running pass 2 — otherwise they poison twins and drop the in-between.

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <map>
#include <vector>

#include "3DMath.h"
#include "CRC.h"
#include "Combiner.h"
#include "Config.h"
#include "FrameBuffer.h"
#include "GBI.h"
#include "N64.h"
#include "RSP.h"
#include "VI.h"
#include "gDP.h"
#include "gSP.h"

#include "nx_log.hpp"

int jfgnx_gliden64_map_int(const char *name);

// Overlay (nx_menu): lifetime totals. wait/drop are updated here; hold is
// incremented from GLideN64Context when a front-buffer present is skipped.
std::atomic<uint32_t> jfgnx_interp_waits{0};
std::atomic<uint32_t> jfgnx_interp_dropped{0};
std::atomic<uint32_t> jfgnx_interp_holds{0};
// gfx-thread diagnostics (logs only): last begin_second_pass over-budget flag,
// lifetime over count, interpCopy blits.
std::atomic<uint32_t> jfgnx_interp_last_over{0};
std::atomic<uint32_t> jfgnx_interp_overs{0};
std::atomic<uint32_t> jfgnx_interp_copy_blits{0};
// FrameBuffer.cpp (gliden64.patch): aux FBO init / destructor. Steady state
// should stay ~0 once FullSync/SETCIMG stop destroy+recreate under ctDisable.
std::atomic<uint32_t> jfgnx_aux_creates{0};
std::atomic<uint32_t> jfgnx_aux_destroys{0};
// rcpFast3d(start, end, type): 0 = main DL, 3/4/5 = clone / refract / blur.
std::atomic<uint32_t> jfgnx_rcp_type{0};
// Pass-2 refusals in the heartbeat window (begin_second_pass / side-task skip).
std::atomic<uint32_t> jfgnx_p2_skip_jumped{0};
std::atomic<uint32_t> jfgnx_p2_skip_hold{0};
std::atomic<uint32_t> jfgnx_p2_skip_twins{0};
std::atomic<uint32_t> jfgnx_p2_skip_side{0};
std::atomic<uint32_t> jfgnx_p2_skip_work{0};

// Diagnostics only: number of compiled combiners, so the heartbeat can show
// how many new shader programs a window needed (compile stutter vs fill).
extern "C" u32 jfgnx_gliden64_combiner_count() {
	return CombinerInfo::get().getCombinerCount();
}

void jfgnx_log_effective_gliden64_config() {
	static bool logged = false;
	if (logged) {
		return;
	}
	logged = true;
	// Live plugin config.* after Config_LoadConfig / validate — not the seed line.
	// EnableClipping is the SetDefault key; LoadConfig reads enableClipping.
	nx_log("config efectiva=enableClipping=%u EnableClipping=%d copyAuxToRDRAM=%u copyToRDRAM=%u "
		   "bgMode=%u enableDitheringQuantization=%u rdramImageDitheringMode=%u nativeResFactor=%u "
		   "threadedVideo=%u fbInfoDisabled=%u",
		   config.generalEmulation.enableClipping, jfgnx_gliden64_map_int("EnableClipping"),
		   config.frameBufferEmulation.copyAuxToRDRAM, config.frameBufferEmulation.copyToRDRAM,
		   config.graphics2D.bgMode, config.generalEmulation.enableDitheringQuantization,
		   config.generalEmulation.rdramImageDitheringMode,
		   config.frameBufferEmulation.nativeResFactor, config.video.threadedVideo,
		   config.frameBufferEmulation.fbInfoDisabled);
}

// GraphicsDrawer.cpp (gliden64.patch): skip the CPU triangle walk that only
// measures buffer height once the main FB is already full.
bool g_jfgnxSkipKnownMaxY = true;

namespace {

constexpr u32 kMatrixBytes = 64;
constexpr u32 kTagAddrMask = 0x00FFFFFFu;
constexpr u32 kGexIdIgnore = 0x0;
constexpr u32 kGexIdAuto = 0xFFFFFFFFu;
constexpr u32 kBoneWalk = 0x2000;
constexpr u32 kRunawayCommands = 250000;

constexpr f32 kCutRotation = 0.25f;
constexpr f32 kCutTranslation = 5000.0f;

constexpr u32 kPass2MaxUs = 15000;
constexpr bool kPredictPass2 = true;
constexpr u32 kHysteresisFrames = 15;
constexpr u32 kHysteresisWindow = 8;
constexpr bool kReplayDecisions = true;

constexpr u64 kFnvOffset = 0xcbf29ce484222325ULL;
constexpr u64 kFnvPrime = 0x100000001b3ULL;

struct MatrixTag {
	std::atomic<u32> address{0};
	std::atomic<u32> id{0};
	std::atomic<u32> check{0};
	std::atomic<u32> sequence{0};
	f32 model[16] = {};
};

struct BoneBufferTag {
	std::atomic<u32> address{0};
	std::atomic<u32> id{0};
};

MatrixTag g_matrixTags[1 << 14];
BoneBufferTag g_boneTags[1 << 12];

MatrixTag &matrixTagFor(u32 address) {
	return g_matrixTags[(address >> 6) & ((1 << 14) - 1)];
}

BoneBufferTag &boneTagFor(u32 address) {
	return g_boneTags[(address >> 6) & ((1 << 12) - 1)];
}

u32 tagAddress(u32 address) {
	return address & kTagAddrMask;
}

u32 matrixBytesCheck(u32 address) {
	if (RDRAM == nullptr)
		return 0;
	u32 hash = 2166136261u;
	for (u32 i = 0; i < kMatrixBytes; i++)
		hash = (hash ^ RDRAM[(address + i) & kTagAddrMask]) * 16777619u;
	return hash;
}

bool copyTagModel(u32 address, f32 out[4][4]) {
	const MatrixTag &tag = matrixTagFor(address);
	const u32 before = tag.sequence.load(std::memory_order_acquire);
	if ((before & 1) || tag.address.load(std::memory_order_relaxed) != address)
		return false;
	std::memcpy(out, tag.model, sizeof(f32) * 16);
	std::atomic_thread_fence(std::memory_order_acquire);
	return tag.sequence.load(std::memory_order_relaxed) == before;
}

u32 lookupBoneBuffer(u32 address, u32 &offsetInBuffer) {
	address = tagAddress(address);
	for (u32 back = 0; back <= kBoneWalk; back += kMatrixBytes) {
		if (back > address)
			break;
		const BoneBufferTag &tag = boneTagFor(address - back);
		if (tag.address.load(std::memory_order_acquire) == (address - back)) {
			offsetInBuffer = back;
			return tag.id.load(std::memory_order_relaxed);
		}
	}
	return 0;
}

u32 sanitizeId(u32 id) {
	if (id == kGexIdIgnore || id == kGexIdAuto)
		return 1;
	return id;
}

void count_interp_copy(FrameBuffer *buffer, u32 slot, bool save) {
	buffer->interpCopy(slot, save);
	jfgnx_interp_copy_blits.fetch_add(1, std::memory_order_relaxed);
}

void interp_swap_color(FrameBuffer *buffer, u32 slot) {
	buffer->interpSwapColor(slot);
}

struct LoadedMatrix {
	u32 address = 0;
	u8 index = 0;
	u8 multiply = 0;
	u32 id = 0;
	u32 id_index = 0;
	bool is_camera = false;
	bool has_model = false;
	f32 m[4][4] = {};
	f32 model[4][4] = {};
};

std::vector<LoadedMatrix> matrices_current;
std::vector<LoadedMatrix> matrices_previous;
std::map<u32, u32> id_counts;
std::map<u64, size_t> previous_by_id;

u32 current_bone_id = 0;
u32 current_bone_buffer = 0;

u32 pass2_last_us = 0;
u32 pass2_average_us = 0;
u32 pass2_frame = 0;
u32 frames_begun = 0;
u32 hold_until = 0;
u32 last_over = 0;

bool substituting = false;
bool pass2_diverged = false;
bool vertices_diverged_frame = false;

u64 command_hash = kFnvOffset;
u64 command_count = 0;
u64 first_pass_command_hash = 0;
u64 first_pass_command_count = 0;
u32 g_dlCommandCount = 0;

std::vector<bool> first_pass_decisions;
size_t decision_rank = 0;

struct VertexLoad {
	u32 address;
	u64 hash;
};
std::vector<VertexLoad> vertices_current;
size_t vertex_rank = 0;
size_t substitute_rank = 0;

u32 saved_address = 0;
FrameBuffer *saved_buffer = nullptr;

// Known-ahead subset of jfgnx_interp_begin_second_pass (wanted / hold_until /
// empty twins / MSAA). Camera cut and the 15 ms budget are only known after
// pass 1, so those frames still pay save_state/CRC/FNV and then drop pass 2.
bool collect_maps = false;
bool pass2_work = false;
bool side_task_active = false;
bool side_saved_collect = false;
bool side_saved_work = false;

struct InBetween {
	FrameBuffer *buffer;
	bool wait_for_other_buffer;
	u32 frame;
};
std::map<u32, InBetween> in_between;
FrameBuffer *in_between_shown = nullptr;

gSPInfo first_pass_gsp;
gDPInfo first_pass_gdp;
u64 first_pass_tmem[512];

alignas(16) f32 camera_interp[4][4] = {};
alignas(16) f32 camera_prev[4][4] = {};
bool have_camera_prev = false;
bool have_camera_interp = false;

u64 id_key(u32 id, u32 index) {
	return (static_cast<u64>(id) << 32) | index;
}

bool hold_active() {
	return static_cast<s32>(hold_until - frames_begun) > 0;
}

void drop_interp_maps() {
	matrices_current.clear();
	matrices_previous.clear();
	previous_by_id.clear();
	vertices_current.clear();
	first_pass_decisions.clear();
	id_counts.clear();
}

void copy_mtx(f32 dst[4][4], const f32 src[4][4]) {
	std::memcpy(dst, src, sizeof(f32) * 16);
}

void lerp_elements(f32 out[4][4], const f32 before[4][4], const f32 now[4][4]) {
	for (int r = 0; r < 4; r++) {
		for (int c = 0; c < 4; c++)
			out[r][c] = 0.5f * (before[r][c] + now[r][c]);
	}
}

struct MatrixDelta {
	f32 linear = 0.0f;
	f32 translation = 0.0f;
	f32 projective = 0.0f;
};

MatrixDelta matrix_delta(const f32 a[4][4], const f32 b[4][4]) {
	MatrixDelta d;
	for (int r = 0; r < 3; r++) {
		d.translation = std::max(d.translation, std::fabs(a[3][r] - b[3][r]));
		for (int c = 0; c < 3; c++)
			d.linear = std::max(d.linear, std::fabs(a[r][c] - b[r][c]));
	}
	for (int r = 0; r < 4; r++)
		d.projective = std::max(d.projective, std::fabs(a[r][3] - b[r][3]));
	return d;
}

bool camera_cut(const f32 before[4][4], const f32 now[4][4]) {
	const MatrixDelta d = matrix_delta(before, now);
	return d.linear >= kCutRotation || d.translation >= kCutTranslation ||
		   d.projective >= 0.05f;
}

struct Quat {
	f32 w, x, y, z;
};

f32 vec3_length(f32 x, f32 y, f32 z) {
	return std::sqrt(x * x + y * y + z * z);
}

Quat quat_from_rows(const f32 r[3][3]) {
	const f32 m00 = r[0][0], m10 = r[0][1], m20 = r[0][2];
	const f32 m01 = r[1][0], m11 = r[1][1], m21 = r[1][2];
	const f32 m02 = r[2][0], m12 = r[2][1], m22 = r[2][2];
	const f32 trace = m00 + m11 + m22;
	Quat q;
	if (trace > 0.0f) {
		const f32 s = 0.5f / std::sqrt(trace + 1.0f);
		q.w = 0.25f / s;
		q.x = (m21 - m12) * s;
		q.y = (m02 - m20) * s;
		q.z = (m10 - m01) * s;
	} else if (m00 > m11 && m00 > m22) {
		const f32 s = 2.0f * std::sqrt(1.0f + m00 - m11 - m22);
		q.w = (m21 - m12) / s;
		q.x = 0.25f * s;
		q.y = (m01 + m10) / s;
		q.z = (m02 + m20) / s;
	} else if (m11 > m22) {
		const f32 s = 2.0f * std::sqrt(1.0f + m11 - m00 - m22);
		q.w = (m02 - m20) / s;
		q.x = (m01 + m10) / s;
		q.y = 0.25f * s;
		q.z = (m12 + m21) / s;
	} else {
		const f32 s = 2.0f * std::sqrt(1.0f + m22 - m00 - m11);
		q.w = (m10 - m01) / s;
		q.x = (m02 + m20) / s;
		q.y = (m12 + m21) / s;
		q.z = 0.25f * s;
	}
	return q;
}

void quat_to_rows(const Quat &q, f32 r[3][3]) {
	const f32 xx = q.x * q.x, yy = q.y * q.y, zz = q.z * q.z;
	const f32 xy = q.x * q.y, xz = q.x * q.z, yz = q.y * q.z;
	const f32 wx = q.w * q.x, wy = q.w * q.y, wz = q.w * q.z;
	r[0][0] = 1.0f - 2.0f * (yy + zz);
	r[0][1] = 2.0f * (xy + wz);
	r[0][2] = 2.0f * (xz - wy);
	r[1][0] = 2.0f * (xy - wz);
	r[1][1] = 1.0f - 2.0f * (xx + zz);
	r[1][2] = 2.0f * (yz + wx);
	r[2][0] = 2.0f * (xz + wy);
	r[2][1] = 2.0f * (yz - wx);
	r[2][2] = 1.0f - 2.0f * (xx + yy);
}

Quat quat_nlerp(Quat a, Quat b) {
	if (a.w * b.w + a.x * b.x + a.y * b.y + a.z * b.z < 0.0f) {
		b.w = -b.w;
		b.x = -b.x;
		b.y = -b.y;
		b.z = -b.z;
	}
	Quat q{a.w + b.w, a.x + b.x, a.y + b.y, a.z + b.z};
	const f32 len = std::sqrt(q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z);
	if (len < 1e-8f)
		return {1.0f, 0.0f, 0.0f, 0.0f};
	const f32 n = 1.0f / len;
	q.w *= n;
	q.x *= n;
	q.y *= n;
	q.z *= n;
	return q;
}

bool lerp_decomposed(f32 out[4][4], const f32 before[4][4], const f32 now[4][4]) {
	f32 sa[3], sb[3];
	f32 ra[3][3], rb[3][3];
	for (int row = 0; row < 3; row++) {
		sa[row] = vec3_length(before[row][0], before[row][1], before[row][2]);
		sb[row] = vec3_length(now[row][0], now[row][1], now[row][2]);
		if (sa[row] < 1e-4f || sb[row] < 1e-4f)
			return false;
		const f32 ia = 1.0f / sa[row];
		const f32 ib = 1.0f / sb[row];
		for (int col = 0; col < 3; col++) {
			ra[row][col] = before[row][col] * ia;
			rb[row][col] = now[row][col] * ib;
		}
	}
	f32 rot[3][3];
	quat_to_rows(quat_nlerp(quat_from_rows(ra), quat_from_rows(rb)), rot);
	for (int row = 0; row < 3; row++) {
		const f32 scale = 0.5f * (sa[row] + sb[row]);
		for (int col = 0; col < 3; col++)
			out[row][col] = rot[row][col] * scale;
	}
	for (int col = 0; col < 3; col++)
		out[3][col] = 0.5f * (before[3][col] + now[3][col]);
	for (int row = 0; row < 4; row++)
		out[row][3] = 0.5f * (before[row][3] + now[row][3]);
	return true;
}

void lerp_model(f32 out[4][4], const f32 before[4][4], const f32 now[4][4]) {
	if (!lerp_decomposed(out, before, now))
		lerp_elements(out, before, now);
}

u32 resolveMatrixId(u32 address, u8 index, u8 multiply, const f32 mtx[4][4],
					bool &has_model, f32 model[4][4]) {
	has_model = false;
	const u32 tagged = tagAddress(address);

	if (index == 0 && multiply == 0)
		return 0;

	const MatrixTag &tag = matrixTagFor(tagged);
	if (tag.address.load(std::memory_order_acquire) == tagged) {
		const u32 check = tag.check.load(std::memory_order_relaxed);
		if (check == matrixBytesCheck(tagged)) {
			const u32 id = tag.id.load(std::memory_order_relaxed);
			has_model = copyTagModel(tagged, model);
			return id;
		}
	}

	if (multiply == 0)
		return 0;

	u32 offsetInBuffer = 0;
	u32 parentId = current_bone_id;
	if (parentId != 0 && tagged >= current_bone_buffer &&
		(tagged - current_bone_buffer) <= kBoneWalk)
		offsetInBuffer = tagged - current_bone_buffer;
	else
		parentId = lookupBoneBuffer(tagged, offsetInBuffer);
	if (parentId == 0)
		return 0;

	has_model = true;
	copy_mtx(model, mtx);
	return sanitizeId((parentId * 2654435761u) ^ ((offsetInBuffer / kMatrixBytes) * 40503u));
}

ptrdiff_t id_twin(const LoadedMatrix &now) {
	if (now.id == 0)
		return -1;
	const auto found = previous_by_id.find(id_key(now.id, now.id_index));
	if (found == previous_by_id.end())
		return -1;
	const LoadedMatrix &before = matrices_previous[found->second];
	if (before.index != now.index || before.multiply != now.multiply)
		return -1;
	return static_cast<ptrdiff_t>(found->second);
}

ptrdiff_t camera_twin(size_t rank) {
	const LoadedMatrix &now = matrices_current[rank];
	size_t ordinal = 0;
	for (size_t i = 0; i < rank; i++) {
		if (matrices_current[i].is_camera)
			ordinal++;
	}
	size_t seen = 0;
	for (size_t j = 0; j < matrices_previous.size(); j++) {
		const LoadedMatrix &before = matrices_previous[j];
		if (!before.is_camera)
			continue;
		if (seen++ != ordinal)
			continue;
		if (before.index != now.index || before.multiply != now.multiply)
			return -1;
		if (camera_cut(before.m, now.m))
			return -1;
		return static_cast<ptrdiff_t>(j);
	}
	return -1;
}

FrameBuffer *saved_frame() {
	FrameBuffer *buffer = frameBufferList().findBuffer(saved_address);
	return buffer == saved_buffer ? buffer : nullptr;
}

void log_once_camera() {
	static bool logged = false;
	if (logged)
		return;
	logged = true;
	nx_log("RT64EX camera interpolated (DMA index 0, load)");
}

void log_once_model() {
	static bool logged = false;
	if (logged)
		return;
	logged = true;
	nx_log("RT64EX model interpolated (camera-free lerp + MultMatrix)");
}

} // namespace

void rt64_jfg_tag_matrix(uint32_t address, uint32_t id, uint32_t check, const float *model) {
	address = tagAddress(address);
	MatrixTag &tag = matrixTagFor(address);
	tag.sequence.fetch_add(1, std::memory_order_acq_rel);
	tag.address.store(0, std::memory_order_relaxed);
	tag.id.store(id, std::memory_order_relaxed);
	tag.check.store(check, std::memory_order_relaxed);
	if (model != nullptr)
		std::memcpy(tag.model, model, sizeof(tag.model));
	else
		std::memset(tag.model, 0, sizeof(tag.model));
	tag.address.store(address, std::memory_order_relaxed);
	tag.sequence.fetch_add(1, std::memory_order_release);
}

void rt64_jfg_tag_bone_buffer(uint32_t address, uint32_t id) {
	address = tagAddress(address);
	BoneBufferTag &tag = boneTagFor(address);
	tag.address.store(0, std::memory_order_relaxed);
	tag.id.store(id, std::memory_order_relaxed);
	tag.address.store(address, std::memory_order_release);
}

void RT64EX_OnDmaOffsets(u32 mtxoffset, u32 vtxoffset) {
	(void)vtxoffset;
	if (!collect_maps && !substituting) {
		current_bone_id = 0;
		current_bone_buffer = 0;
		return;
	}
	u32 offsetInBuffer = 0;
	const u32 id = (mtxoffset != 0) ? lookupBoneBuffer(mtxoffset, offsetInBuffer) : 0;
	current_bone_id = id;
	current_bone_buffer = id ? (tagAddress(mtxoffset) - offsetInBuffer) : 0;
}

void RT64EX_OnProcessDList() {
	current_bone_id = 0;
	current_bone_buffer = 0;
}

void RT64EX_OnCommand(u32 w0, u32 w1) {
	++g_dlCommandCount;
	if (g_dlCommandCount >= kRunawayCommands) {
		static bool logged_runaway = false;
		if (!logged_runaway) {
			logged_runaway = true;
			nx_log("RT64EX abort runaway DL at cmd #%u PC=0x%08X w0=0x%08X", g_dlCommandCount,
				   RSP.PC[RSP.PCi] - 8, w0);
		}
		RSP.halt = true;
		return;
	}
	if (!pass2_work && !substituting)
		return;
	command_hash = (command_hash ^ ((static_cast<u64>(w0) << 32) | w1)) * kFnvPrime;
	command_count++;
}

bool RT64EX_OnDecision(bool taken) {
	if (!substituting) {
		if (pass2_work)
			first_pass_decisions.push_back(taken);
		return taken;
	}
	const size_t rank = decision_rank++;
	if (rank >= first_pass_decisions.size())
		return taken;
	const bool first = first_pass_decisions[rank];
	return kReplayDecisions ? first : taken;
}

void RT64EX_OnVertices(u32 address, u32 size) {
	if (!substituting && !pass2_work)
		return;
	u64 hash = 0;
	if (isRDRAMRangeValid(address, size))
		hash = CRC_Calculate(0xFFFFFFFF, RDRAM + address, size);
	if (!substituting) {
		vertices_current.push_back({address, hash});
		return;
	}
	const size_t rank = vertex_rank++;
	if (rank >= vertices_current.size() || vertices_current[rank].address != address ||
		vertices_current[rank].hash != hash) {
		pass2_diverged = true;
		vertices_diverged_frame = true;
	}
}

void RT64EX_OnDmaMatrix(u32 address, u8 index, u8 multiply, f32 mtx[4][4]) {
	if (index == 0 && multiply == 0) {
		current_bone_id = 0;
		current_bone_buffer = 0;
	}

	if (!substituting) {
		if (!collect_maps)
			return;
		LoadedMatrix loaded;
		loaded.address = address;
		loaded.index = index;
		loaded.multiply = multiply;
		loaded.is_camera = (index == 0 && multiply == 0);
		copy_mtx(loaded.m, mtx);
		loaded.id = resolveMatrixId(address, index, multiply, mtx, loaded.has_model, loaded.model);
		if (loaded.id != 0)
			loaded.id_index = id_counts[loaded.id]++;
		matrices_current.push_back(loaded);
		return;
	}

	const size_t rank = substitute_rank++;
	if (pass2_diverged)
		return;
	if (rank >= matrices_current.size()) {
		pass2_diverged = true;
		return;
	}
	const LoadedMatrix &now = matrices_current[rank];
	if (now.address != address || now.index != index || now.multiply != multiply ||
		std::memcmp(now.m, mtx, sizeof(now.m)) != 0) {
		pass2_diverged = true;
		return;
	}

	const ptrdiff_t twin = now.is_camera ? camera_twin(rank) : id_twin(now);

	if (now.is_camera) {
		if (twin >= 0) {
			// View/projection is not a rigid TRS. lerp_model's quat round-trip
			// shifts the whole image even when the camera is still (title and
			// idle flicker). Element-wise lerp is a no-op when before == now.
			lerp_elements(mtx, matrices_previous[twin].m, now.m);
			log_once_camera();
		}
		copy_mtx(camera_interp, mtx);
		have_camera_interp = true;
		return;
	}

	if (now.id == 0 || twin < 0)
		return;

	const LoadedMatrix &before = matrices_previous[twin];
	const f32 (*model_before)[4] = before.has_model ? before.model : before.m;
	const f32 (*model_now)[4] = now.has_model ? now.model : now.m;
	alignas(16) f32 model_lerp[4][4];
	lerp_model(model_lerp, model_before, model_now);

	if (now.multiply) {
		// Bone / camera-free model: gSPDMAMatrix will MultMatrix(camera, mtx).
		copy_mtx(mtx, model_lerp);
		log_once_model();
		return;
	}

	// Tagged load of a combined camera*model. Rebuild from the interpolated
	// camera and the camera-free model so the fixed-point combined does not
	// shake. Without a camera this pass, leave the game's matrix.
	if (!have_camera_interp || !now.has_model || !before.has_model)
		return;
	MultMatrix(camera_interp, model_lerp, mtx);
	log_once_model();
}

extern "C" u32 jfgnx_take_dl_command_count() {
	const u32 n = g_dlCommandCount;
	g_dlCommandCount = 0;
	return n;
}

extern "C" void jfgnx_note_rcp_type(u32 type) {
	jfgnx_rcp_type.store(type, std::memory_order_release);
}

extern "C" u32 jfgnx_last_rcp_type() {
	return jfgnx_rcp_type.load(std::memory_order_acquire);
}

extern "C" bool jfgnx_rcp_is_side_task() {
	const u32 type = jfgnx_last_rcp_type();
	return type == 3 || type == 4 || type == 5;
}

extern "C" void jfgnx_interp_begin_side_task() {
	if (side_task_active) {
		return;
	}
	side_saved_collect = collect_maps;
	side_saved_work = pass2_work;
	collect_maps = false;
	pass2_work = false;
	g_dlCommandCount = 0;
	side_task_active = true;
}

extern "C" void jfgnx_interp_end_side_task() {
	if (!side_task_active) {
		return;
	}
	collect_maps = side_saved_collect;
	pass2_work = side_saved_work;
	side_task_active = false;
}

extern "C" void jfgnx_interp_note_side_skip() {
	jfgnx_p2_skip_side.fetch_add(1, std::memory_order_relaxed);
}

extern "C" void jfgnx_interp_frame_begin(bool wanted) {
	frames_begun++;
	command_hash = kFnvOffset;
	command_count = 0;
	g_dlCommandCount = 0;
	current_bone_id = 0;
	current_bone_buffer = 0;

	if (!wanted) {
		collect_maps = false;
		pass2_work = false;
		drop_interp_maps();
		// A Frame Rate switch at runtime must not leave an older in-between
		// eligible for the next VI (it would bypass the 30 fps per-tick cap).
		in_between.clear();
		in_between_shown = nullptr;
		return;
	}

	collect_maps = true;
	if (!matrices_current.empty())
		std::swap(matrices_previous, matrices_current);
	matrices_current.clear();
	vertices_current.clear();
	first_pass_decisions.clear();
	previous_by_id.clear();
	for (size_t i = 0; i < matrices_previous.size(); i++) {
		const LoadedMatrix &m = matrices_previous[i];
		if (m.id != 0)
			previous_by_id.emplace(id_key(m.id, m.id_index), i);
	}
	id_counts.clear();
	// Same known-ahead refusals as begin_second_pass. jumped / over stay
	// after pass 1.
	pass2_work = !hold_active() && !matrices_previous.empty() &&
				 config.video.multisampling == 0;
}

extern "C" void jfgnx_interp_pass2_done(u32 us) {
	pass2_frame = frames_begun;
	pass2_last_us = us;
	pass2_average_us =
		pass2_average_us == 0 ? us : pass2_average_us + (static_cast<s32>(us - pass2_average_us) / 8);
}

extern "C" bool jfgnx_interp_begin_second_pass(u32 first_pass_us, bool wanted) {
	FrameBuffer *buffer = frameBufferList().getCurrent();
	if (buffer != nullptr)
		in_between.erase(buffer->m_startAddress);

	const bool jumped = have_camera_prev && camera_cut(camera_prev, gSP.matrix.modelView[0]);
	copy_mtx(camera_prev, gSP.matrix.modelView[0]);
	have_camera_prev = true;
	copy_mtx(camera_interp, gSP.matrix.modelView[0]);
	have_camera_interp = true;

	const bool measured = kPredictPass2 && pass2_last_us != 0 && frames_begun - pass2_frame <= 2;
	const u32 predicted_pass2_us =
		measured ? std::max(pass2_last_us, pass2_average_us) : first_pass_us;
	const bool over = !jumped && first_pass_us + predicted_pass2_us > 2 * kPass2MaxUs;
	jfgnx_interp_last_over.store(over ? 1u : 0u, std::memory_order_relaxed);
	if (over) {
		jfgnx_interp_overs.fetch_add(1, std::memory_order_relaxed);
		if (last_over != 0 && frames_begun - last_over <= kHysteresisWindow)
			hold_until = frames_begun + kHysteresisFrames;
		last_over = frames_begun;
	}
	if (!wanted) {
		return false;
	}
	if (jumped) {
		jfgnx_p2_skip_jumped.fetch_add(1, std::memory_order_relaxed);
		return false;
	}
	if (over) {
		return false;
	}
	if (hold_active()) {
		jfgnx_p2_skip_hold.fetch_add(1, std::memory_order_relaxed);
		return false;
	}
	if (matrices_previous.empty() || buffer == nullptr || config.video.multisampling != 0) {
		jfgnx_p2_skip_twins.fetch_add(1, std::memory_order_relaxed);
		return false;
	}
	if (!pass2_work) {
		jfgnx_p2_skip_work.fetch_add(1, std::memory_order_relaxed);
		static bool logged_skip = false;
		if (!logged_skip) {
			logged_skip = true;
			nx_log("RT64EX skip pass 2: save_state/CRC omitted");
		}
		return false;
	}

	// Real image stays on the FBO for claim_screen_update; slot 0 is the twin.
	count_interp_copy(buffer, 0, true);
	saved_buffer = buffer;
	saved_address = buffer->m_startAddress;
	substituting = true;
	pass2_diverged = false;
	first_pass_command_hash = command_hash;
	first_pass_command_count = command_count;
	command_hash = kFnvOffset;
	command_count = 0;
	g_dlCommandCount = 0;
	decision_rank = 0;
	vertex_rank = 0;
	vertices_diverged_frame = false;
	substitute_rank = 0;
	current_bone_id = 0;
	current_bone_buffer = 0;
	return true;
}

extern "C" void jfgnx_interp_end_second_pass() {
	substituting = false;
	if (FrameBuffer *buffer = saved_frame()) {
		// FBO has the in-between; slot 0 has the real image from begin.
		// Swap attachments: FBO shows real again (hold / wait-for-other-buffer).
		interp_swap_color(buffer, 0);
		const bool vertices_differ =
			vertices_diverged_frame || vertex_rank != vertices_current.size();
		const bool commands_differ =
			command_hash != first_pass_command_hash || command_count != first_pass_command_count;
		if (pass2_diverged || vertices_differ || commands_differ ||
			substitute_rank != matrices_current.size()) {
			return;
		}
		const u32 origin = (REG.VI_ORIGIN != nullptr) ? *REG.VI_ORIGIN : 0;
		in_between[buffer->m_startAddress] = {
			buffer, frameBufferList().findBuffer(origin) == buffer, frames_begun};
	}
}

extern "C" bool jfgnx_front_buffer_redrawn(u32 origin) {
	const FrameBuffer *buffer = frameBufferList().findBuffer(origin & RDRAMSize);
	return buffer != nullptr && buffer->m_changed;
}

extern "C" bool jfgnx_interp_present_in_between(u32 origin) {
	FrameBuffer *shown = frameBufferList().findBuffer(origin);
	for (auto &pending : in_between) {
		if (pending.second.buffer != shown)
			pending.second.wait_for_other_buffer = false;
	}
	if (shown == nullptr)
		return false;
	const auto pending = in_between.find(shown->m_startAddress);
	if (pending == in_between.end())
		return false;
	if (pending->second.wait_for_other_buffer) {
		if (shown->m_changed && frames_begun != pending->second.frame) {
			in_between.erase(pending);
			jfgnx_interp_dropped.fetch_add(1, std::memory_order_relaxed);
		} else {
			jfgnx_interp_waits.fetch_add(1, std::memory_order_relaxed);
		}
		return false;
	}
	const bool same_buffer = pending->second.buffer == shown;
	in_between.erase(pending);
	if (!same_buffer)
		return false;
	interp_swap_color(shown, 0);
	in_between_shown = shown;
	return true;
}

extern "C" void jfgnx_interp_present_done() {
	if (in_between_shown != nullptr)
		interp_swap_color(in_between_shown, 0);
	in_between_shown = nullptr;
}

extern "C" bool jfgnx_vi_buffer_info(u32 origin, u32 *start, u32 *width, u32 *height) {
	FrameBuffer *buf = frameBufferList().findBuffer(origin);
	if (buf == nullptr) {
		return false;
	}
	if (start != nullptr) {
		*start = buf->m_startAddress;
	}
	if (width != nullptr) {
		*width = buf->m_width;
	}
	if (height != nullptr) {
		*height = VI.height != 0 ? VI.height : buf->m_height;
	}
	return true;
}

extern "C" void jfgnx_rt64ex_save_state() {
	if (!pass2_work)
		return;
	first_pass_gsp = gSP;
	first_pass_gdp = gDP;
	std::memcpy(first_pass_tmem, TMEM, sizeof(first_pass_tmem));
}

extern "C" void jfgnx_rt64ex_restore_state() {
	const auto color_image = gDP.colorImage;
	const u32 depth_image = gDP.depthImageAddress;
	// Leftover bits after pass 1 (e.g. COLORBUFFER). Kitchen-sink OR of every
	// CHANGED_* forced blend / viewport / unread fog bits on the first draw of
	// pass 2 even when the DL had not dirtied them. ProcessDList already sets
	// MATRIX|LIGHT|LOOKAT|GEOMETRYMODE. CombinerInfo::update and
	// updateParameters always run. TMEM/TILE/TEXTURE only if pass 1 wrote them
	// (continuation DLs can draw with leftover tiles before a load).
	u32 gsp_bits = gSP.changed;
	u32 gdp_bits = gDP.changed;
	if (std::memcmp(&gSP.viewport, &first_pass_gsp.viewport, sizeof(gSP.viewport)) != 0)
		gsp_bits |= CHANGED_VIEWPORT;
	if (gSP.texture.on != first_pass_gsp.texture.on ||
		gSP.texture.tile != first_pass_gsp.texture.tile ||
		gSP.texture.level != first_pass_gsp.texture.level ||
		gSP.texture.scales != first_pass_gsp.texture.scales ||
		gSP.texture.scalet != first_pass_gsp.texture.scalet ||
		gSP.textureTile[0] != first_pass_gsp.textureTile[0] ||
		gSP.textureTile[1] != first_pass_gsp.textureTile[1])
		gsp_bits |= CHANGED_TEXTURE;
	const gDPScissor &now_scissor = gDP.scissor;
	const gDPScissor &saved_scissor = first_pass_gdp.scissor;
	if (now_scissor.mode != saved_scissor.mode || now_scissor.ulx != saved_scissor.ulx ||
		now_scissor.uly != saved_scissor.uly || now_scissor.lrx != saved_scissor.lrx ||
		now_scissor.lry != saved_scissor.lry || now_scissor.xh != saved_scissor.xh ||
		now_scissor.yh != saved_scissor.yh || now_scissor.xl != saved_scissor.xl ||
		now_scissor.yl != saved_scissor.yl)
		gdp_bits |= CHANGED_SCISSOR | CHANGED_REJECT_BOX;
	if (gDP.otherMode._u64 != first_pass_gdp.otherMode._u64)
		gdp_bits |= CHANGED_RENDERMODE | CHANGED_CYCLETYPE;
	if (std::memcmp(TMEM, first_pass_tmem, sizeof(first_pass_tmem)) != 0 ||
		std::memcmp(gDP.tiles, first_pass_gdp.tiles, sizeof(gDP.tiles)) != 0)
		gdp_bits |= CHANGED_TMEM | CHANGED_TILE;
	gSP = first_pass_gsp;
	gDP = first_pass_gdp;
	gDP.colorImage = color_image;
	gDP.depthImageAddress = depth_image;
	std::memcpy(TMEM, first_pass_tmem, sizeof(first_pass_tmem));
	gSP.changed = gsp_bits;
	gDP.changed = gdp_bits;
}
