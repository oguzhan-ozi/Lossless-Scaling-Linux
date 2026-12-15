# LSFG 3.1 Compute Pipeline Specification (from `Lossless.dll` v3.2.2.0)

Static analysis of `Lossless.dll` (`LSFG3::CreateResources` @ `0x18001e890`, `LSFG3::LoadShaders` @ `0x18001fe10`, `LSFG3::PushFrame` @ `0x180020260`, `LSFG3::Run` @ `0x180020d90`) cross-checked with `spirv-dis` of embedded `RT_RCDATA` resources `303..400`.

## 1. Shader Resource Mapping (`RT_RCDATA` IDs)

`Lossless.dll` embeds 49 LSFG3 shaders in three parallel sets:
- DXBC: `254..302`
- SPIR-V FP16 (`OpCapability Float16` on `306..351`): `303..351` (`DXBC_ID + 49`)
- SPIR-V FP32: `352..400` (`DXBC_ID + 98`)

| Slot (this offset) | Role | DXBC ID | SPIR-V FP16 | SPIR-V FP32 | LocalSize | Bindings |
|---|---|---|---|---|---|---|
| `+0x1128` | `copy_in` (crop + float32 copy) | 254 | 303 | 352 | 8x8x1 | `Input1@32`, `Output1@48(Rgba32f)`, `cb@0` |
| `+0x1130` | `mipmaps` (7-level R8 pyramid) | 255 | 304 | 353 | 32x32x1 | `Sampler@16`, `Input1@32`, `Output0..6@48..54(R8)`, `cb@0` |
| `+0x11f0` | `generate` (final frame synthesis) | 256 | 305 | 354 | 16x16x1 | `Sampler@16`, `Sampler1@17`, `Input1..5@32..36`, `Output1@48(Unknown)`, `cb@0` |

### Quality Mode (`performance_mode == false`)
- `+0x1138..+0x1150` (`alpha0..alpha3`): DXBC `267..270` -> SPV FP16 `316..319` / FP32 `365..368`
- `+0x1158..+0x1170` (`delta0..delta3` + `delta4`?): DXBC `259..262` -> SPV FP16 `308..311` / FP32 `357..360`
- `+0x1178..+0x1190` (`epsilon0..epsilon4`): DXBC `263..266` -> SPV FP16 `312..315` / FP32 `361..364`
- `+0x1198..+0x11b0` (`gamma0..gamma3` / fine): DXBC `271..274` -> SPV FP16 `320..323` / FP32 `369..372`
- `+0x11b8` (coarse-to-mid flow init): DXBC `257` -> SPV FP16 `306` / FP32 `355`
- `+0x11c0` (mid-to-fine flow): DXBC `258` -> SPV FP16 `307` / FP32 `356`
- `+0x11c8..+0x11e8` (UI detection): DXBC `275..279` -> SPV FP16 `324..328` / FP32 `373..377`

### Performance Mode (`performance_mode == true`)
- `+0x1138..+0x1150`: DXBC `290..293` -> SPV FP16 `339..342` / FP32 `388..391`
- `+0x1158..+0x1170`: DXBC `282..285` -> SPV FP16 `331..334` / FP32 `380..383`
- `+0x1178..+0x1190`: DXBC `286..289` -> SPV FP16 `335..338` / FP32 `384..387`
- `+0x1198..+0x11b0`: DXBC `294..297` -> SPV FP16 `343..346` / FP32 `392..395`
- `+0x11b8`: DXBC `280` -> SPV FP16 `329` / FP32 `378`
- `+0x11c0`: DXBC `281` -> SPV FP16 `330` / FP32 `379`
- `+0x11c8..+0x11e8`: DXBC `298..302` -> SPV FP16 `347..351` / FP32 `396..400`

---

## 2. Dimensions & Flow Scale Clamping (`CreateResources`)

Given cropped input `(W, H)` and requested `flow_scale` (`0.25..1.0`):
1. `channels = (performance_mode ? 2 : 4)` (`[rsi+0xc]` and `[rsi+0x10]` for feature/beta channels = `2`/`5`? Wait: `0x18001e8f4` sets `alpha_ch = 2, beta_ch = 5` in Performance mode and `alpha_ch = 4, beta_ch = 8` in Quality mode — note `beta` has 2 ping-pong sets of 4 images!).
2. `flow_w = round(W * flow_scale)`, `flow_h = round(H * flow_scale)`
3. `num_mip_levels = (flow_h > 512.0f) ? 7 : 6` (`[rsi+0x14]`)
4. `num_s_levels = num_mip_levels - 2` (or `ui_rate + 3` -> `0x18001e945`: `[rsi+0x3c] + 3`, where `[rsi+0x3c]` is `num_mip_levels - 3`? No: `[rsi+0x3c]` is an input parameter `1..3` -> `num_s_levels` = `flow_levels`, default `4` or `5` when `ui_rate = 1`).
   Specifically, if `(floor(ceil(ceil(flow_w * 0.5) * 0.5) / 2^5) < 1)` or same for `flow_h`:
   `min_scale = max(2^7 / W, 2^7 / H)`, `flow_scale = ceil(min_scale * 100.0) / 100.0`, recompute `flow_w = round(W * flow_scale)`, `flow_h = round(H * flow_scale)`.
5. `ResolutionInvScale = 1.0f / flow_scale`.

## 3. Constant Buffer (`cb`, Binding 0, `48` bytes per mip level `0..num_mip_levels-1`)

| Offset | Type | Field | Value |
|---|---|---|---|
| `0` | `uint32[2]` | `InputOffset` | `(crop_left, crop_top)` |
| `8` | `uint32` | `FirstIter` | `1` if `level == num_mip_levels - 1`, else `0` |
| `12` | `uint32` | `FirstIterS` | `1` if `level == num_s_levels - 1`, else `0` |
| `16` | `uint32` | `AdvancedColorKind` | `0` (SDR) / `1` (scRGB) / `2` (PQ) |
| `20` | `uint32` | `HdrSupport` | `0` or `1` |
| `24` | `float` | `ResolutionInvScale` | `1.0f / flow_scale` |
| `28` | `float` | `Timestamp` | Interpolation fraction `t` in `(0.0, 1.0)` |
| `32` | `float` | `UiThreshold` | Default `0.5f` |

## 4. Textures (`CreateResources`)

1. `preprocessed_input[2]` (`VK_FORMAT_R32G32B32A32_SFLOAT`): size `(W, H)`
2. `mipmaps[7]` (`VK_FORMAT_R8_UNORM`): level `i` = `(flow_w >> i, flow_h >> i)` (`flow_w / 2^i`)
3. `feat_pyramid[3][4][num_mip_levels]` (`VK_FORMAT_R8G8B8A8_UNORM`): `(ceil(ceil(flow_w / 2^lvl) * 0.5) * 0.5)` -> `ceil(ceil((flow_w / 2^lvl) * 0.5) * 0.5)` (i.e. quarter resolution of each mip level, `4` channels in Quality, `3` in Perf? Note `alpha_ch = 2` in Perf, `4` in Quality; `beta_ch = 5`? Wait: `0x18001f04a` creates `4` feature maps in Quality and `3` in Perf, `0x18001f22c` creates `alpha[alpha_ch][num_mip_levels]` and `beta[beta_ch][num_mip_levels]`).
4. `alpha[4][num_mip_levels]` (`VK_FORMAT_R8G8B8A8_UNORM`): quarter-res of each mip level (`ceil(ceil((flow_w / 2^lvl)*0.5)*0.5)`).
5. `beta[8][num_mip_levels]` (`VK_FORMAT_R8G8B8A8_UNORM`): two sets of 4 (`0..3` and `4..7`) at quarter-res of each mip level.
6. `ui_mask[6]` (`VK_FORMAT_R8_UNORM`): if `ui_detection`: `i == 0` is `(ceil(ceil(flow_w*0.5)*0.5), ...)`, `i = 1..5` is `(ceil(ceil((flow_w / 2^i)*0.5)*0.5), ...)`.
7. `flow_a[num_mip_levels]` (`VK_FORMAT_R16G16B16A16_SFLOAT`): quarter-res of each mip level.
8. `flow_b[num_s_levels]` (`VK_FORMAT_R16G16B16A16_SFLOAT`): quarter-res of each mip level `0..num_s_levels-1`.
9. `flow_c[num_s_levels]` (`VK_FORMAT_R16G16B16A16_SFLOAT`): half-res of each mip level `0..num_s_levels-1` (`ceil((flow_w / 2^lvl) * 0.5)`).
10. `output[2]` (`VK_FORMAT_R8G8B8A8_UNORM` or `R16G16B16A16_SFLOAT`): size `(W, H)`.

## 5. Samplers
- `Sampler0` (`[rsi+0x60]`): Linear, Border `(0,0,0,0)` (used in `PushFrame`)
- `Sampler1` (`[rsi+0x68]`): Linear, Border `(1,1,1,1)` (used as `Sampler@16` in `Run`)
- `Sampler2` (`[rsi+0x70]`): Linear, ClampToEdge (used as `Sampler1@17` in both `PushFrame` and `Run`)

## 6. Execution Order

### `PushFrame(rawInputImage)`
1. Toggle `buf_idx = (buf_idx - 1) & 1`.
2. **Pass P1 (`+0x1128`, 303/352)**: `cb[0]`, `Input1 = rawInputImage`, `Output1 = preprocessed_input[buf_idx]`. Dispatch `(ceil(W/8), ceil(H/8), 1)`.
3. **Pass P2 (`+0x1130`, 304/353)**: `cb[0]`, `Input1 = preprocessed_input[buf_idx]`, `Output0..6 = mipmaps[0..6]`. Dispatch `(ceil(flow_w/64), ceil(flow_h/64), 1)` (Wait: `0x1800448f4` = `0.015625 = 1/64`, because LocalSize is 32x32 and each thread processes 2x2!).
4. Advance `frame_idx = (frame_idx + 1) % 3`.
5. For `lvl = num_mip_levels - 1` down to `0`:
   - Bind `cb[lvl]`.
   - **Pass P3 (`+0x1138`)**: `Input1 = mipmaps[min(lvl, 6)]`, `Output = alpha[0..1][lvl]` (or `[0]` in Perf). Dispatch `(ceil(qW/8), ceil(qH/8), 1)`.
   - **Pass P4 (`+0x1140`)**: `Input1..2 = alpha[0..1][lvl]`, `Output = alpha[2..3][lvl]`. Dispatch `(ceil(qW/8), ceil(qH/8), 1)`.
   - **Pass P5 (`+0x1148`)**: `Input1..4 = alpha[0..3][lvl]`, `Output = beta[0..3][lvl]` (in Perf `beta[0..1]`). Dispatch `(ceil(qW/16), ceil(qH/16), 1)`? (`0.0625` = `1/16`, wait: check divisor!).
   - **Pass P6 (`+0x1150`)**: `Input1..4 = beta[0..3][lvl]` (+ `alpha` in Perf), `Output = feat_pyramid[frame_idx][0..3][lvl]`.

### `Run(timestamp)`
1. Set `cb[lvl].Timestamp = timestamp` for all levels.
2. Optional UI detection (if enabled, 5 passes `+0x11c8..+0x11e8`).
3. For `lvl = num_mip_levels - 1` down to `0`:
   - **Coarse init (`+0x11b8`)**: Inputs `feat_pyramid[prev][0..3][lvl]`, `feat_pyramid[curr][0..3][lvl]`, `flow_a[lvl+1]` (if `lvl < num_mip_levels - 1`) -> Outputs `beta[0..2][lvl]`.
   - **Delta 0..3 (`+0x1158..+0x1170`)**: ping-pong `beta[0..3][lvl]` <-> `beta[4..7][lvl]`, then `delta4` (`+0x1170`) outputs `flow_a[lvl]`.
   - If `lvl < num_s_levels`:
     - **Mid init (`+0x11c0`)**: Inputs `feat_pyramid[prev]` & `feat_pyramid[curr]` (and `feat_pyramid[oldest]` in Quality), `flow_a[lvl+1]`, `flow_b[lvl+1]` -> Outputs `beta[0..1][lvl]`.
     - **Epsilon 0..4 (`+0x1178..+0x1190`)**: ping-pong `beta[0..3]` <-> `beta[4..7]`, `epsilon4` outputs `flow_a[lvl]`.
     - **Fine init (`+0x11c0`)**: Inputs `feat_pyramid[prev/curr]`, `flow_a[lvl+1]`, `flow_b[lvl+1]` -> Outputs `beta[0..1][lvl]`.
     - **Gamma 0..3 (`+0x1198..+0x11b0`)**: ping-pong `beta[0..3]` <-> `beta[4..7]`, `gamma3` outputs `flow_c[lvl]`.
4. **Generate (`+0x11f0`, 305/354)**:
   - `cb[0]` (`Timestamp = t`, `ResolutionInvScale = 1.0f / flow_scale`)
   - `Input1 = preprocessed_input[1 - buf_idx]` (prev frame)
   - `Input2 = preprocessed_input[buf_idx]` (curr frame)
   - `Input3 = flow_a[0]`, `Input4 = flow_b[0]`, `Input5 = flow_c[0]`
   - `Output1 = output[out_idx]`
   - Dispatch `(ceil(W / 16), ceil(H / 16), 1)`.
