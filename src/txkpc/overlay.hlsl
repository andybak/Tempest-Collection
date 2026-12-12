// overlay.hlsl - the TxK PC beta helper's full-screen picture (txkpc_helper.cpp): one triangle covering the screen,
// textured. Compiled by tools\build_txkpc_helper.bat (fxc, D3D11 shader model 4) into overlay_vs.h / overlay_ps.h.
Texture2D tex : register(t0);
SamplerState smp : register(s0);
struct V { float4 pos : SV_Position; float2 uv : TEXCOORD0; };
V vs_main(uint id : SV_VertexID) {
  V o;
  o.uv = float2((id << 1) & 2, id & 2);
  o.pos = float4(o.uv * float2(2, -2) + float2(-1, 1), 0, 1);
  return o;
}
float4 ps_main(V i) : SV_Target { return tex.Sample(smp, i.uv); }
