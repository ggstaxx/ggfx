# `ggfx` 전반적 코드 리뷰 및 단계별 수정 계획

> **기준 커밋**: `5aaa9ca` (`main`) · **코드 규모**: 약 35.4만 줄 (Go 25.2만 / Zig 6.6만 / C·Assembly·virgl 포함)
> **검토 범위**: 루트 공개 API(`ggfx`), `host`, `internal/render`, `vector`, `remote`, `internal/atlas`, `internal/graphicscommand`, `internal/graphics`(SIMD), `internal/shader`, Go 네이티브 드라이버(`metal`/`directx`/`opengl`), Go↔zzfx FFI(`zzfxdriver`), Zig 코어 및 백엔드(`metal`/`dx12`/`vulkan`/`null`), 독립 `virgl` 모듈 전수 정적 리뷰 및 소스 대조 검증.
> **기준 검증 환경**: `darwin/arm64`, Go `1.27.5`, Zig `0.17.1` — `gofmt`, 전 OS `go vet`, `zig build test`(267 pass, Windows 전용 6 skip), `go test -race`(Go Metal, zzfx Metal, `virgl`) 전량 통과 상태에서 신규·잔존 이슈만 선별(이전 [multilayer-review.md](multilayer-review.md) `d595640fc` 해결 항목 제외).

---

## 요약

| 심각도 | 건수 | 주요 영역 |
|---|---:|---|
| **Critical** | 0 | 검증된 상시 메모리 파괴·원격 코드 실행 없음 |
| **High** | 16 | FFI 멀티청크 `HOST_PTR` 에일리어싱(1), DX12/D3D12 UAF·데드락·누수(4), Vulkan/Queue 롤백·무효화·외부 해제(4), API/Remote 정합성(3), 비신뢰 입력 DoS(`shader`·`virgl` 4) |
| **Medium** | 17 | `render`/`vector`/`atlas`/`graphicscommand` 상태·순서(6), Go D3D11(2), Zig ABI/Core/Backends(6), `virgl` 프로토콜·백엔드 드리프트(3+) |
| **Low / 구조** | 다수 | 방어적 경계 검사, 메모리 과대계산, 초대형 단일 파일 및 중복 로직 정리 |

---

## 1. High 심각도 이슈

### A. 메모리 안전성 · GPU UAF · 데드락 · 핸들 정합성

1. **[H-01] `zzfxdriver` 멀티청크 플러시 중 `HOST_PTR` `OP_SET_VERTICES`/`OP_SET_QUADS` 버퍼 에일리어싱**
   - **위치**: [zzfxdriver/graphics.go](../internal/graphicsdriver/zzfxdriver/graphics.go#L1121-L1188), [zzfxdriver/arena.go](../internal/graphicsdriver/zzfxdriver/arena.go#L695-L822), [graphicscommand/commandqueue.go](../internal/graphicscommand/commandqueue.go#L1089-L1135)
   - **원인**: zzfx DX12/Vulkan 백엔드는 `cap_instanced_quads`를 지원하지 않아 쿼드를 `q.fbVertices`/`q.fbIndices`로 확장한다. 단일 `Begin..End` 안의 멀티청크 플러시에서 공유 업로드 아레나 공간이 부족하고 `cur.usingShared == true`라 회전할 수 없으면 `encodeSetVerticesHost`로 폴백하는데, 슬라이스를 복사하거나 중간 플러시하지 않고 raw 포인터만 핀해 기록한다. 다음 청크가 `q.fbVertices`/`q.fbIndices`를 제자리에서 덮어쓰므로 `End()` 시점의 `zzfx_submit`이 손상된 지오메트리를 읽거나 Zig Pass 1(`index out of range`)에서 배치 전체를 거절한다.
   - **해결**: 공유 아레나에 담기지 않을 때 `cur.cmdCount > 0`이면 `submitCurrent(FlushIntermediate)`로 먼저 플러시해 아레나를 회전시키고, 여전히 `HOST_PTR` 폴백이 필요하면 복사 또는 즉시 `FlushIntermediate` 제출로 호출자 슬라이스 재사용과 격리한다.

2. **[H-02] zzfx DX12 `sync_snapshot`의 raw `*Surface` 포인터로 인한 Use-After-Free**
   - **위치**: [dx12/backend.zig](../zzfx/src/dx12/backend.zig#L1708-L1713), [dx12/backend.zig](../zzfx/src/dx12/backend.zig#L2299-L2328), [dx12/backend.zig](../zzfx/src/dx12/backend.zig#L3176-L3209)
   - **원인**: `endBatch(.present)`가 실패 가능 단계 이전에 raw `*Surface`를 `self.sync_snapshot`에 저장하지만, `disposeSurface`가 `surf`를 파괴할 때 제거하지 않고 `abortBatch()`/조기 에러 경로도 비우지 않아 `finishSyncPresent`가 해제된 `*Surface`를 역참조한다.
   - **해결**: `sync_snapshot`에 `u64` surface handle을 저장해 `finishSyncPresent`에서 `surfaces_lock` 하에 살아있는 표면만 조회하고, `abortBatch()` 및 `endBatch` `errdefer`에서 `sync_snapshot`을 비운다.

3. **[H-03] Go D3D12 `Signal(retireFence)` 실패 및 `Close()` 이후 `Dispose()` 시 외부 텍스처 GPU Use-After-Free**
   - **위치**: [directx/graphics12_windows.go](../internal/graphicsdriver/directx/graphics12_windows.go#L1740-L1750), [directx/graphics12_windows.go](../internal/graphicsdriver/directx/graphics12_windows.go#L2692-L2727), [directx/graphics12_windows.go](../internal/graphicsdriver/directx/graphics12_windows.go#L807-L832)
   - **원인**: `ExecuteCommandLists` 직후 `Signal(retireFence)`가 실패하면 `clearActiveExtListTracking()`이 `rec.usedInCurrentList = false`로 초기화해 `lastUsedSerial == 0` 상태가 되며, 후속 `disposeExternalImage()`가 `g.lost`/`g.closed` 확인 없이 실행 중인 GPU 리소스에 즉시 `rec.releaseCOM()`을 호출한다. 또한 `Close()` 타임아웃으로 COM 해제를 포기(`drainExternalResources(false)`)한 뒤에도 후속 `Dispose()`가 `g.closed` 검사 없이 COM을 해제하거나 `g.retiredExternal`에 재등록한다.
   - **해결**: `ExecuteCommandLists` 전에 `everSubmitted`를 기록하고 `disposeExternalImage()`에서 `g.closed` 가드 및 `g.lost != nil`/`everSubmitted` 시 즉시 `releaseCOM()` 금지를 적용한다.

4. **[H-04] Go D3D12 `Close()` 타임아웃 후 `g.lost == nil` 잔류 → `surface12.Dispose()` 영구 데드락**
   - **위치**: [directx/graphics12_windows.go](../internal/graphicsdriver/directx/graphics12_windows.go#L807-L819), [directx/graphics12_windows.go](../internal/graphicsdriver/directx/graphics12_windows.go#L1127-L1150)
   - **원인**: 외부 펜스 대기 타임아웃(`!confirmed`) 시 `g.loseDevice(...)`를 호출하지 않고 `g.surfaces`를 유지한 채 반환하므로, 후속 `surface12.Dispose()`가 `g.closed` 검사 없이 `finishGPUWork(true)` → `WaitForSingleObject(..., INFINITE)`로 영구 정지한다.
   - **해결**: `Close()` `!confirmed` 분기에서 `g.loseDevice(waitErr)`를 래치하고 `surface12.Dispose()` 최상단에 `if g.closed` 가드를 추가한다.

5. **[H-05] zzfx DX12 `waitForQueueIdleBounded` 및 Go D3D12 `signalAndWaitTimeout` 단일 대기(조기 깨어남 루프 누락)**
   - **위치**: [dx12/backend.zig](../zzfx/src/dx12/backend.zig#L4032-L4079), [dx12/backend.zig](../zzfx/src/dx12/backend.zig#L891-L904), [directx/graphics12_windows.go](../internal/graphicsdriver/directx/graphics12_windows.go#L2770-L2805)
   - **원인**: 공유 auto-reset Win32 이벤트가 이전 신호로 조기 깨어나 `completed < target`일 때 남은 데드라인만큼 재대기하지 않고 즉시 실패 반환한다. zzfx DX12에서는 `ext_wait_submitted`가 sticky한 상태에서 `Backend.deinit()`이 teardown 전체를 포기해 디바이스·리소스 전량 누수 및 `ZZFX_ERR_LEAK_DETECTED`를 유발한다.
   - **해결**: 단조 시계 데드라인 루프를 도입해 남은 시간 동안 `SetEventOnCompletion` + 재대기를 반복한다.

6. **[H-06] zzfx Vulkan `endBatch(.present)` 제출 완료 후 non-`DeviceLost` `present_err` 반환 → 커밋 핸들 강제 롤백**
   - **위치**: [vulkan/backend.zig](../zzfx/src/vulkan/backend.zig#L1569-L1606), [zzfx/src/root.zig](../zzfx/src/root.zig#L99-L108)
   - **원인**: `submitActiveCommandBuffer` 성공 뒤 per-surface `present_err`를 그대로 반환해 `root.zig`가 `abortBatch()` + `HandleUndo.rollback()`으로 이미 커밋된 이미지 핸들을 파괴한다(DX12 [backend.zig](../zzfx/src/dx12/backend.zig#L1778-L1782)와 불일치).
   - **해결**: 제출 성공 후에는 `DeviceLost`만 반환하고, 개별 표면 present 오류는 해당 `Surface`에 `needs_recreate`/오류를 래치해 다음 acquire/draw에서 보고한다.

### B. 커맨드 큐 · 아틀라스 · 공개 API 계약

7. **[H-07] `graphicscommand` 비롤백 `End()` 에러(`BatchRolledBack() == false`)의 강제 롤백 처리**
   - **위치**: [graphicscommand/commandqueue.go](../internal/graphicscommand/commandqueue.go#L920-L928), [graphicscommand/commandqueue.go](../internal/graphicscommand/commandqueue.go#L959-L967), [graphicscommand/commandqueue.go](../internal/graphicscommand/commandqueue.go#L1396-L1441)
   - **원인**: `zzfxdriver`가 커밋 성공 후 present/composition 오류(`BatchRolledBack() == false`)를 반환해도 `endFailed = true`가 `settleRollback`에서 무조건 `rolledBack = true`로 처리되어, 그 프레임에 쓰기/blit된 모든 살아있는 `UncommittedImage` 아틀라스 페이지를 `markContentLost()`로 영구 파괴한다.
   - **해결**: `endErr`를 `settleRollback`에 전달해 `batchRollbackReporter`를 구현하면 `r.BatchRolledBack()`을 존중하도록 수정한다.

8. **[H-08] `atlas`/`graphicscommand` 쿼드 드로우 경로 4종의 `InvalidateOnLostDraw()` 누락**
   - **위치**: [atlas/quads.go](../internal/atlas/quads.go#L149), [atlas/quads.go](../internal/atlas/quads.go#L240), [graphicscommand/command.go](../internal/graphicscommand/command.go#L270-L396), [graphicscommand/commandqueue.go](../internal/graphicscommand/commandqueue.go#L311-L395)
   - **원인**: `vector.stencilCache`는 재활용 페이지를 `Clear()` → `Fill()` → `DrawQuad()`로 비우는데, `atlas/quads.go` 4개 경로 모두 `i.invalidateOnLostDraw`를 무시해 유실된 clear 시 스텐실 페이지가 무효화되지 않고 오염된다.
   - **해결**: `drawQuadsCommand`에 `invalidateOnLoss`를 추가(`DrawQuadsOrInvalidate`, `mergeIntoLastQuads`, `commandLost`, `contentDefiningDst`)하고 `atlas/quads.go` 4개 경로에서 분기한다.

9. **[H-09] 외부 이미지 임포트 검증 실패 시 `onRelease` 콜백 오발화**
   - **위치**: [atlas/external.go](../internal/atlas/external.go#L69-L81), [graphicscommand/external.go](../internal/graphicscommand/external.go#L64-L76)
   - **원인**: 드라이버 임포트 후 `validateExternalImageResult(res)`가 실패해 `res.Dispose()`를 호출할 때 `wrappedRelease`가 가드 없이 호출자의 `onRelease`를 호출해 에러 계약 위반 및 이중 해제를 유발한다.
   - **해결**: `atlas.NewExternalImage`에서 `armed atomic.Bool`로 `userRelease`를 감싸 `importFn`이 `err == nil`로 반환된 뒤에만 활성화한다.

10. **[H-10] `Image.DrawImages`가 해제된 외부 이미지 및 교체된 스크린에서 패닉**
    - **위치**: [drawimages.go](../drawimages.go#L63-L65), [render/image.go](../internal/render/image.go#L232-L237)
    - **원인**: `DrawImages`가 `!dr.Image.CanBeSource()`로 사전 패닉시키지만 `render.Image.CanBeSource()`는 `disposed.Load() == true`에도 `false`를 반환한다. `DrawImage`는 no-op인데 `DrawImages`는 패닉한다.
    - **해결**: `render.Image.IsDisposed()`를 노출해 살아있는 비가독 스크린만 사전 패닉시킨다.

11. **[H-11] `remote.Surface` 멀티스레드 첫 프레임 async `Flush(false)` 시 전체 화면 damage 유실 레이스**
    - **위치**: [remote/driver.go](../internal/graphicsdriver/remote/driver.go#L419-L432), [remote/driver.go](../internal/graphicsdriver/remote/driver.go#L719-L733), [render/surface.go](../internal/render/surface.go#L170-L211)
    - **원인**: 초기 `NewScreenImage`가 `resetDamageLocked()`를 호출하고 `render.Surface.Screen`이 초기 생성을 `resizeGen`으로 게이팅하지 않아, 1프레임 비동기 `Flush(false)` 완료 전 2프레임이 부분 `SetDamage`를 기록하면 1프레임의 전체 화면 갱신이 누락된다.
    - **해결**: `remote.Surface.NewScreenImage`에서 초기/교체 모두 `setDamageAllLocked()`를 호출하고, `render.Surface.Screen`의 초기 생성도 `resizeGen`으로 게이팅한다.

### C. 비신뢰 입력 보안 · DoS (`remote`, `shader`, `virgl`)

12. **[H-12] `remote.Replayer` wire-v3 유니폼 버전 재사용 버그 및 공유 메모리 TOCTOU 에일리어싱**
    - **위치**: [remote/replay.go](../internal/graphicsdriver/remote/replay.go#L476-L494), [remote/replay.go](../internal/graphicsdriver/remote/replay.go#L1553-L1636)
    - **원인**: `!reuseInternal`/`!reuseUser` 새 유니폼 수신 시 `last*Driver`를 `0`으로 초기화하지 않아 동일 앱 버전 재전송 또는 `indices == 0` 조기 반환 시 드라이버 버전 유일성이 깨진다. 또한 오프스크린 `!reuseInternal && !reuseUser` 경로(`:1618`)에서 복사본 대신 mutable `wireUniforms`를 그대로 전달한다.
    - **해결**: `!reuse*`일 때 `indices == 0` 이전 즉시 `last*Driver = 0`으로 초기화하고 항상 `last*Uniform` 복사본에서 `uniformScratch`로 조립해 전달한다.

13. **[H-13] `shader.CompileUntrusted`/`CompileUntrusted3D` Call-Graph 인라이닝 폭탄·GLSL 무한루프·소스 길이 상한 부재**
    - **위치**: [shader/shader.go](../internal/shader/shader.go#L202-L265), [shader/shader.go](../internal/shader/shader.go#L788-L866)
    - **원인**: 비재귀 호출 DAG(`f0..f28`) 1.5~2 KiB 셰이더가 모든 제한을 통과해 인라이닝 시 2^28 연산/로컬 메모리 폭발을 일으키며, `CompileUntrusted` 자체에 직접 `len(src)` 제한이 없고 GLSL 백엔드는 `ForceLoopBounding`을 지원하지 않는다.
    - **해결**: `untrusted` 모드에 직접 소스 바이트 상한과 진입점 기준 DAG 전이 확장(문장·표현식·인라인 로컬 변수 바이트) 예산을 강제하고, GLSL/untrusted 루프 중첩 상한을 추가한다.

14. **[H-14] `virgl/tgsi` 중첩 `BGNLOOP` 컴파일 지수 폭발 DoS**
    - **위치**: [virgl/internal/tgsi/flow.go](../virgl/internal/tgsi/flow.go#L22-L64)
    - **원인**: `UIF`와 `BGNLOOP`가 `maxDepth = 32`를 공유해 중첩 루프 깊이에 따라 FXC 컴파일 시간이 지수적으로 폭증한다.
    - **해결**: `BGNLOOP` 전용 `maxLoopDepth`(예: 6)와 총 루프 수 상한을 별도 강제한다.

15. **[H-15] `virgl/metal` 프로세스 전역 `textQuarantine` 영구 마비 및 전역 링크 직렬화**
    - **위치**: [virgl/internal/metal/cache_darwin.go](../virgl/internal/metal/cache_darwin.go#L338-L415), [virgl/internal/metal/copy_darwin.go](../virgl/internal/metal/copy_darwin.go#L167-L175)
    - **원인**: 전역 싱글톤 `quarantine`이 1,024건 도달 시 `q.full = true`로 프로세스 전체와 내장 `copyPipeline`까지 영구 차단하며, 동기 XPC 링크 전체 동안 전역 뮤텍스를 보유해 모든 연결을 직렬화한다.
    - **해결**: 키별 singleflight 락으로 직렬화를 해소하고 실패 예산을 디바이스/연결 단위로 격리하며 `copyPipeline`을 면제/선컴파일한다.

16. **[H-16] `virgl-vtest` Slowloris·사전 GPU 디바이스 생성 및 `virgl` 버퍼 메모리 회계 우회**
    - **위치**: [virgl/cmd/virgl-vtest/serve.go](../virgl/cmd/virgl-vtest/serve.go#L33), [virgl/cmd/virgl-vtest/serve.go](../virgl/cmd/virgl-vtest/serve.go#L156-L198), [virgl/resource.go](../virgl/resource.go#L330-L336), [virgl/vtest/server.go](../virgl/vtest/server.go#L243-L250)
    - **원인**: `virgl-vtest`는 4개 연결 상한에 데드라인이 없어 Slowloris DoS에 취약하고 첫 바이트 읽기 전에 GPU 디바이스를 생성한다. `resourceTable.charge`는 버퍼에 `MinResourceBytes` 하한과 CPU+GPU 이중 상주를 반영하지 않아 65,536×1B 버퍼(64 KiB 과금)로 ~1 GiB GPU 메모리를 점유할 수 있다.
    - **해결**: 첫 핸드셰이크를 짧은 데드라인으로 검증한 뒤 `s.open()`을 지연 호출하고 읽기/쓰기 데드라인을 적용하며, 버퍼에 `CPU + max(GPU, MinResourceBytes)` 과금을 적용하고 `vtest/server.go`에서 `body = nil`로 조기 해제한다.

---

## 2. Medium 심각도 이슈

| ID | 영역 | 핵심 요약 | 위치 |
|---|---|---|---|
| **M-01** | `ggfx` | `NewImageFromImageWithOptions(..., PixelFormatAlpha)`가 해제된 NV12를 불투명 흰색(`0xFF`)으로 채움 | [image.go](../image.go#L460-L470) |
| **M-02** | `render` | `DrainDisposals`/`Trim`에 `deviceReady` 가드 누락 및 `Trim`이 `lifecycleM.RLock()` 보유 중 `sweep(now)` 호출(3-way 데드락 잠재) | [render/render.go](../internal/render/render.go#L417-L462) |
| **M-03** | `vector` | `FillPath`/`StrokePath`가 읽기 전용 외부 이미지에 지연 작업을 적재해 후속 무관 호출에서 패닉 | [vector/fill.go](../vector/fill.go#L130-L175) |
| **M-04** | `render` | 비-NV12 외부 이미지 빈 서브이미지 `ReadPixels` 시 불필요한 GPU 풀 플러시 및 0×0 readback | [render/image.go](../internal/render/image.go#L587-L603) |
| **M-05** | `atlas` | `deferredReleases`가 `deferredActive` 전체 뒤에 실행되어 프레임 밖 `ext.Deallocate()` FIFO 순서 역전 | [atlas/deferred.go](../internal/atlas/deferred.go#L565-L635) |
| **M-06** | `graphicscommand` | `NewExternalImage`/`PollExternalReleases`/`SubmitWouldWait`의 `terminalErr` 미검사·미래치 및 `Trim`의 `pendingDisposals` 미정리 | [graphicscommand/external.go](../internal/graphicscommand/external.go#L60-L80), [graphicscommand/dmabuf.go](../internal/graphicscommand/dmabuf.go#L36-L62), [graphicscommand/commandqueue.go](../internal/graphicscommand/commandqueue.go#L1750-L1765) |
| **M-07** | `directx` (D3D11) | `Close()` 타임아웃 후 `surface11.Dispose()`/`disposeExternalImage()`가 `g.closed` 미검사로 유기 COM 조작 | [directx/graphics11_windows.go](../internal/graphicsdriver/directx/graphics11_windows.go#L595-L610), [directx/graphics11_windows.go](../internal/graphicsdriver/directx/graphics11_windows.go#L886-L908) |
| **M-08** | `directx` (D3D11) | `prepareDraw`/`uploadConstantBuffer`의 매핑 버퍼 경계 검사 누락 | [directx/graphics11_windows.go](../internal/graphicsdriver/directx/graphics11_windows.go#L1468-L1476), [directx/shader11_windows.go](../internal/graphicsdriver/directx/shader11_windows.go#L116-L129) |
| **M-09** | `zig` (`root.zig`) | `zzfx_memory_stats` `dev.isLost()` 미검사 및 `struct_size` 미스탬핑, `set_loops`/`set_motion_layers` `DeviceLost` 미래치 | [zzfx/src/root.zig](../zzfx/src/root.zig#L1769-L1782), [zzfx/src/root.zig](../zzfx/src/root.zig#L642-L688) |
| **M-10** | `zig` (`replayer.zig`) | 외장 GPU 공유 아레나(`cpu_base == null`)에서 `vertex_float_count < 12` 미검사 및 Pass 2 결정론적 검증 누락 | [zzfx/src/replayer.zig](../zzfx/src/replayer.zig#L600-L613) |
| **M-11** | `zzfxdriver` / `dynlib` | `noexec` 캐시 폴백 미연동, 추출 파일 `0o755` 권한·symlink 미검사, `linkedLibraryPath()` CWD 폴백, `libCache` pin 미반영, Windows 상대경로 `LoadLibraryExW` | [zzfxdriver/extract.go](../internal/graphicsdriver/zzfxdriver/extract.go#L49-L108), [zzfxdriver/library.go](../internal/graphicsdriver/zzfxdriver/library.go#L854-L922), [zzfx/src/dynlib.zig](../zzfx/src/dynlib.zig#L25-L79) |
| **M-12** | `zig` (`HandleUndo`) | 동일 배치 내 새 스크린 이미지 생성→폐기 후 롤백 시 `prev_screen_image_id` 미복원 | [zzfx/src/null/backend.zig](../zzfx/src/null/backend.zig#L438-L466) (및 Metal/DX12/Vulkan) |
| **M-13** | `zig/dx12` | `finishSyncPresent`에서 `sc.present()` 실패에도 `presented=true`로 `commitFrame` 호출(100ms 스톨) 및 `occluded` 오설정 | [dx12/backend.zig](../zzfx/src/dx12/backend.zig#L3173-L3205) |
| **M-14** | `zig/metal` | `motion.zig` `src.sprite` 정렬 미검증 `@alignCast`, `iosurface.zig` 높이 `@intCast`, `apply()` 실패 시 `dirty` 조기 해제 및 `s.content` 오캐싱 | [metal/motion.zig](../zzfx/src/metal/motion.zig#L1503), [metal/iosurface.zig](../zzfx/src/metal/iosurface.zig#L179-L180), [metal/motion.zig](../zzfx/src/metal/motion.zig#L1831-L1844) |
| **M-15** | `virgl` | `buildDraw`가 정렬/`First+Count`/`BaseVertex`/blend 검증 전에 `pipelineFor`를 호출해 컴파일 증폭 | [virgl/draw.go](../virgl/draw.go#L406-L432) |
| **M-16** | `virgl/metal` | 잠재적 mid-draw 샘플러 캐시 eviction UAF (`reserveSamplers()` 누락) | [virgl/internal/metal/draw_darwin.go](../virgl/internal/metal/draw_darwin.go#L496-L511) |
| **M-17** | `virgl` | Caps(`max_texture_lod_bias=16`) vs 백엔드 불일치, `drawRect` 드리프트, `RESOURCE_BUSY_WAIT` 무시, `CmdSetFramebufferStateNoAttach` 무시, `bindSamplerStates` `start!=0` 거절, `validateTextureBox` `H==1` stride 무시 | [virgl/caps.go](../virgl/caps.go#L109), [virgl/vtest/server.go](../virgl/vtest/server.go#L257-L266), [virgl/decoder.go](../virgl/decoder.go#L58), [virgl/sampler.go](../virgl/sampler.go#L247), [virgl/resource.go](../virgl/resource.go#L425) |

---

## 3. Low 이슈 및 아키텍처 개선 목록

- **API·경계 방어**: [host/surface.go](../host/surface.go#L123-L312) `s == nil` 가드 일관화, [uniforms.go](../uniforms.go#L53-L80)/[shader.go](../shader.go#L81) nil 가드, [remote/remote.go](../remote/remote.go#L198-L215) `LocalInfo` 락 일원화 및 nil/disposed target 에러 반환, [remote/driver.go](../internal/graphicsdriver/remote/driver.go#L281-L287) `newID()` wrap·[wire.go](../internal/graphicsdriver/remote/wire.go#L333-L342) `enc.bytes` 길이 검사, [image.go](../image.go#L250)/[host/host.go](../host/host.go#L258) 외부 이미지 주석 최신화.
- **내부/드라이버**: [render/pixelcache.go](../internal/render/pixelcache.go#L114-L119) `tileSize()` 32-bit 오버플로(`int64`), [atlas/external.go](../internal/atlas/external.go#L82-L104) NV12 플레인 메모리 과대계산(~3.33×), [atlas/image.go](../internal/atlas/image.go#L1572-L1573) `now == recent.Window` `0` 센티넬 충돌, [graphicscommand/shader.go](../internal/graphicscommand/shader.go#L22-L28) `nextShaderID` atomic 전환, [zzfxdriver/arena.go](../internal/graphicsdriver/zzfxdriver/arena.go#L971) `lastUserDwords` 추적, [zzfxdriver/graphics.go](../internal/graphicsdriver/zzfxdriver/graphics.go#L442-L472) `Trim`/`ReadPixels` 후 `verticesLost`/`quadsLost` 설정, [zzfxdriver/dmabuf.go](../internal/graphicsdriver/zzfxdriver/dmabuf.go#L42-L80) `hasDMABufExternal()` 게이팅, [directx/graphics11_windows.go](../internal/graphicsdriver/directx/graphics11_windows.go#L1854-L1870)/[graphics12_windows.go](../internal/graphicsdriver/directx/graphics12_windows.go#L2473-L2487) `ValidateD3DSharedTextureDesc` 호출 및 `rtvDescriptorHeap` 누수 수정, [metal/external_darwin.go](../internal/graphicsdriver/metal/external_darwin.go#L697-L701) `retireGen: res.maxUsedGen`, [metal/graphics_darwin.go](../internal/graphicsdriver/metal/graphics_darwin.go#L2306-L2342) `DrawTriangles` scissor 클램프, [opengl/graphics.go](../internal/graphicsdriver/opengl/graphics.go#L178) `SwapBuffers` 성공 후 `s.drawn = false`, [vulkan/backend.zig](../zzfx/src/vulkan/backend.zig#L1443) `ext.retired.items.len` backstop, [metal/motion.zig](../zzfx/src/metal/motion.zig#L227) `NSString` 해제, [zzfx/src/time.zig](../zzfx/src/time.zig#L41) Windows `sleepNs` 오버플로, [virgl/shader.go](../virgl/shader.go#L455) HLSL `FakeMissingBindings = false` 및 `preserveNaN` entry 매핑, [virgl/internal/metal/draw_darwin.go](../virgl/internal/metal/draw_darwin.go#L207) 음수 reflection 인덱스 가드.
- **장기 구조 리팩터링(별도 트랙)**: 초대형 파일 분할(`metal/backend.zig` 6.8k, `dx12/backend.zig` 5.8k, `metal/motion.zig` 4.7k, `root.zig` 3.2k, `remote/replay.go` 2.0k, `vector/fill.go` 2.0k), `virgl/internal/gpu3d` 공통 헬퍼 승격, `weakRegistry[T]`/`render/quads.go` 중복 정리.

---

## 4. 단계별 수정 체크리스트

### Phase 1 — 메모리 안전성 · GPU UAF · 데드락 · 롤백 경계
- [x] **H-01**: `zzfxdriver` 멀티청크 `HOST_PTR` `OP_SET_VERTICES`/`OP_SET_QUADS` 버퍼 에일리어싱 수정(슬롯 소유 복사 버퍼 + 기존 `HOST_PTR` 점유 시 `FlushIntermediate` 분리) + 회귀 테스트
- [x] **H-07**: `graphicscommand` 비롤백 `End()` 에러(`BatchRolledBack() == false`) 강제 롤백 방지 + 회귀 테스트
- [x] **H-02 / M-13**: zzfx DX12 `sync_snapshot` 세대 핸들(`u64`) 기반 전환(`abortBatch`/`errdefer` 정리) + `finishSyncPresent` `present` 실패 시 `commitFrame`/`occluded` 수정 + Zig 테스트
- [x] **H-05**: zzfx DX12 `waitForQueueIdleBounded` & Go D3D12 `signalAndWaitTimeout` 단조 시계 데드라인 재대기 루프
- [x] **H-03 / H-04 / M-07 / M-08 / Low(DX)**: Go D3D12 `everSubmitted` 기반 `Signal` 실패 UAF 방지·`Close` 타임아웃 `loseDevice`/`g.closed` 가드 + Go D3D11 `g.closed` 가드·`uploadConstantBuffer` 경계 검사 + `ValidateD3DSharedTextureDesc` + `rtvDescriptorHeap` 해제
- [x] **H-06 / M-12 / Low(Vk)**: zzfx Vulkan `endBatch(.present)` 제출 후 per-surface `present_err` 격리 + `ext.retired.items.len` backstop + `HandleUndo` `rollbackNewImage` 스크린 이미지 복원 + Zig 테스트

### Phase 2 — API · 아틀라스 · 커맨드 큐 · 외부 텍스처 계약 정합성
- [x] **H-08**: `atlas`/`graphicscommand` 쿼드 경로 4종 `InvalidateOnLostDraw()` 전파 + 회귀 테스트
- [x] **H-09 / M-05 / M-06 / Low(Atlas/Queue)**: 외부 임포트 실패 `onRelease` `armed` 가드 + `NewExternalImage`/`PollExternalReleases`/`SubmitWouldWait` `terminalErr` 연동 + `Trim` `pendingDisposals` 정리 + `deferredReleases` FIFO 통합 + `atlas.Trim` `hasLowSince`/`hasSparseSince` 및 NV12 BPP 회계 + `nextShaderID` atomic + 회귀 테스트
- [x] **H-10 / H-11 / M-01 / M-02 / M-03 / M-04 / Low(API/Render)**: `render.Image.IsDisposed()`/`IsExternal()` 분리 + `DrawImages` 수정 + NV12 `PixelFormatAlpha` 수정 + `vector.FillPath` 외부 이미지 패닉 + 빈 서브이미지 `ReadPixels` 단락 + `render.DrainDisposals`/`Trim` `deviceReady` & 락 분리 + `pixelCache.tileSize()` `int64` + `render.Surface.Screen` 초기 생성 시 동기 `SetDamage(nil)` 및 `remote.Surface.NewScreenImage` 초기 damage 보존 + `host.Surface`/`Shader`/`Uniforms` nil 가드 및 주석 최신화 + 회귀 테스트

### Phase 3 — zzfx Core/Metal/Loader 하드닝 & 비신뢰 입력 보안 (`remote`, `shader`)
- [x] **H-12 / Low(Remote)**: `remote.Replayer` wire-v3 유니폼 바이트 변경 감지·`indices == 0` 버전 무효화·`wireUniforms` TOCTOU 제거 + `LocalInfo` 락 일원화 + nil/disposed target·`newID()`·`enc.bytes` 방어 + 회귀 테스트
- [x] **H-13**: `shader.CompileUntrusted`/`CompileUntrusted3D` 소스 크기 상한(256 KiB) + Call-Graph DAG 전이 확장(문장·인라인 로컬 변수·루프 중첩 깊이) 예산 검증 + 회귀 테스트
- [x] **M-09 / M-10 / M-11 / M-14 / Low(zzfx/Go Drivers)**: `root.zig` `zzfx_memory_stats`·`set_loops`/`set_motion_layers` `DeviceLost` + `replayer.zig` Pass 1 `vertex_float_count < 12` + `motion.zig` `@alignCast`/`apply()` `had_failure`/`NSString` + `iosurface.zig` 상한 + `time.zig` overflow + `zzfxdriver` `lastUserDwords`/`verticesLost`/`hasDMABufExternal`/로더·추출 하드닝 + Go Metal `retireGen`/`DrawTriangles` scissor + OpenGL `present()` `s.drawn` + 테스트

### Phase 4 — `virgl` 보안 · 프로토콜 · 백엔드 드리프트 수정
- [x] **H-14 / H-15 / H-16**: `tgsi` `BGNLOOP` 전용 `maxLoopDepth`(6)/`maxLoopCount`(64) + Metal `textQuarantine` per-key in-flight 병렬화·디바이스별 한도(64)·`copyPipeline` 면제 + `virgl-vtest` 핸드셰이크 사전 검증·읽기/쓰기 데드라인 + `resourceTable.gpuBuffer` `MinResourceBytes`/CPU+GPU 이중 상주 회계 + `vtest/server.go` `body = nil` + 테스트
- [x] **M-15 / M-16 / M-17 / Low(Virgl)**: `buildDraw` `pipelineFor` 이전 `PipelineDesc`/`DrawCall` 사전 검증 + Metal `reserveSamplers()` & 음수 reflection 인덱스 가드 + `RESOURCE_BUSY_WAIT` `BusyWaiter` 연동(`Decoder.BusyWait` device-lost 검사; Mesa `probe.stream` 호환을 위해 unref 핸들 허용) + `bindSamplerStates` `start > 0` 허용 + `validateTextureBox` `H == 1` under-stride 거부(Mesa `Stride >= rowLen` 유지) + HLSL `FakeMissingBindings = false` & `preserveNaN` `EntryPointNames` 매핑 + 테스트 (`CmdSetFramebufferStateNoAttach`는 기존 `TestDrawIgnoredCommands` 계약 유지, `Caps` 기본값은 `caps_v2.bin` 회귀 계약 유지)

### 추가 작업 — `zig` → `zzfx` 전면 리네임
- [x] 디렉토리(`zzfx/`), Go 패키지(`internal/graphicsdriver/zzfxdriver`), 빌드 태그(`zzfx`, `zzfxnoembed`), 드라이버 구현명(`GGFX_DRIVER=zzfx`, `GGFX_GRAPHICS_LIBRARY=zzfx`, `host.DriverImplementation() == "zzfx"`), 라이브러리명(`libzzfx_driver.{dylib,so}` / `zzfx_driver.dll`), C 헤더(`zzfx/include/zzfx_driver.h`), C ABI 심볼(`zzfx_*`, `Zzfx*`, `ZZFX_*`), 골든 배치(`ZZFXB3`), 스크립트(`scripts/*-zzfx-*`), CI 워크플로우(`.github/workflows/*.yml`), 설계 문서(`docs/zzfx-driver-design.md`) 전면 변경 및 교차 검증 완료
