#include "mh_overlay.h"

#include <d3d11.h>
#include <d3dcompiler.h>
#include <dxgi.h>
#include <windows.h>

#include <cstdio>
#include <cstring>
#include <new>

#include "mh_com.h"
#include "mh_font.h"
#include "mh_gpu_metrics.h"
#include "mh_runtime.h"

namespace {

using mh::FontAtlas;
using mh::GpuStats;
using mh::gpuStats;
using mh::Runtime;

constexpr int kMaxVertices = 6 * 1024;

struct Vertex {
    float x, y;
    float r, g, b, a;
    float u, v;
};

void emitQuad(Vertex* vertices, int& count, float x, float y, float width, float height,
              float u0, float v0, float u1, float v1, float r, float g, float b, float a,
              float screen_width, float screen_height) noexcept {
    if (count + 6 > kMaxVertices)
        return;
    const float left = 2.0f * x / screen_width - 1.0f;
    const float top = 1.0f - 2.0f * y / screen_height;
    const float right = 2.0f * (x + width) / screen_width - 1.0f;
    const float bottom = 1.0f - 2.0f * (y + height) / screen_height;

    vertices[count++] = Vertex{left, top, r, g, b, a, u0, v0};
    vertices[count++] = Vertex{right, top, r, g, b, a, u1, v0};
    vertices[count++] = Vertex{left, bottom, r, g, b, a, u0, v1};
    vertices[count++] = Vertex{left, bottom, r, g, b, a, u0, v1};
    vertices[count++] = Vertex{right, top, r, g, b, a, u1, v0};
    vertices[count++] = Vertex{right, bottom, r, g, b, a, u1, v1};
}

struct Resources {
    ID3D11Device* device = nullptr;
    ComRef<ID3D11DeviceContext> context;
    ComRef<ID3D11Texture2D> atlas_texture;
    ComRef<ID3D11ShaderResourceView> atlas_view;
    ComRef<ID3D11SamplerState> sampler;
    ComRef<ID3D11BlendState> blend;
    ComRef<ID3D11Buffer> vertex_buffer;
    ComRef<ID3D11VertexShader> vertex_shader;
    ComRef<ID3D11PixelShader> pixel_shader;
    ComRef<ID3D11InputLayout> input_layout;
    ComRef<ID3D11RenderTargetView> render_target;
    ID3D11Texture2D* render_target_backbuffer = nullptr;
    bool ready = false;
};

Resources resources;
unsigned overlay_draws = 0;

const char* vertex_shader_code =
    "struct VIn { float2 pos : POSITION; float4 color : COLOR; float2 uv : TEXCOORD; };\n"
    "struct VOut { float4 pos : SV_POSITION; float4 color : COLOR; float2 uv : TEXCOORD; };\n"
    "VOut main(VIn input) { VOut output; output.pos = float4(input.pos, 0.0, 1.0); "
    "output.color = input.color; output.uv = input.uv; return output; }\n";

const char* pixel_shader_code =
    "Texture2D atlas : register(t0);\n"
    "SamplerState linear_sampler : register(s0);\n"
    "struct VOut { float4 pos : SV_POSITION; float4 color : COLOR; float2 uv : TEXCOORD; };\n"
    "float4 main(VOut input) : SV_Target { return input.color * atlas.Sample(linear_sampler, "
    "input.uv); }\n";

void releaseResources() noexcept {
    resources.render_target.reset();
    resources.input_layout.reset();
    resources.pixel_shader.reset();
    resources.vertex_shader.reset();
    resources.vertex_buffer.reset();
    resources.blend.reset();
    resources.sampler.reset();
    resources.atlas_view.reset();
    resources.atlas_texture.reset();
    resources.context.reset();
    resources.device = nullptr;
    resources.render_target_backbuffer = nullptr;
    resources.ready = false;
}

bool createResources(ID3D11Device* device, const FontAtlas& font) noexcept {
    if (resources.device == device && resources.ready)
        return true;
    releaseResources();
    resources.device = device;

    device->GetImmediateContext(resources.context.address());
    if (!resources.context)
        return false;

    D3D11_TEXTURE2D_DESC texture_desc{};
    texture_desc.Width = FontAtlas::kSize;
    texture_desc.Height = FontAtlas::kSize;
    texture_desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    texture_desc.Usage = D3D11_USAGE_DEFAULT;
    texture_desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    texture_desc.MipLevels = 1;
    texture_desc.ArraySize = 1;
    texture_desc.SampleDesc.Count = 1;
    D3D11_SUBRESOURCE_DATA texture_data{};
    texture_data.pSysMem = font.pixels;
    texture_data.SysMemPitch = FontAtlas::kSize * 4;
    if (FAILED(device->CreateTexture2D(&texture_desc, &texture_data,
                                       resources.atlas_texture.address())))
        return false;
    if (FAILED(device->CreateShaderResourceView(resources.atlas_texture.get(), nullptr,
                                                resources.atlas_view.address())))
        return false;

    D3D11_SAMPLER_DESC sampler_desc{};
    sampler_desc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sampler_desc.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler_desc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler_desc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    if (FAILED(device->CreateSamplerState(&sampler_desc, resources.sampler.address())))
        return false;

    D3D11_BLEND_DESC blend_desc{};
    blend_desc.RenderTarget[0].BlendEnable = TRUE;
    blend_desc.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    blend_desc.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    blend_desc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    blend_desc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    blend_desc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    blend_desc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    blend_desc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    if (FAILED(device->CreateBlendState(&blend_desc, resources.blend.address())))
        return false;

    D3D11_BUFFER_DESC buffer_desc{};
    buffer_desc.ByteWidth = sizeof(Vertex) * kMaxVertices;
    buffer_desc.Usage = D3D11_USAGE_DYNAMIC;
    buffer_desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    buffer_desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (FAILED(device->CreateBuffer(&buffer_desc, nullptr, resources.vertex_buffer.address())))
        return false;

    ComRef<ID3DBlob> vertex_blob;
    ComRef<ID3DBlob> pixel_blob;
    ComRef<ID3DBlob> errors;
    if (FAILED(D3DCompile(vertex_shader_code, std::strlen(vertex_shader_code), nullptr, nullptr,
                          nullptr, "main", "vs_4_0", 0, 0, vertex_blob.address(),
                          errors.address())) ||
        FAILED(D3DCompile(pixel_shader_code, std::strlen(pixel_shader_code), nullptr, nullptr,
                          nullptr, "main", "ps_4_0", 0, 0, pixel_blob.address(),
                          errors.address()))) {
        return false;
    }
    if (FAILED(device->CreateVertexShader(vertex_blob->GetBufferPointer(),
                                          vertex_blob->GetBufferSize(), nullptr,
                                          resources.vertex_shader.address())) ||
        FAILED(device->CreatePixelShader(pixel_blob->GetBufferPointer(),
                                         pixel_blob->GetBufferSize(), nullptr,
                                         resources.pixel_shader.address()))) {
        return false;
    }

    D3D11_INPUT_ELEMENT_DESC layout[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 8, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0},
    };
    if (FAILED(device->CreateInputLayout(layout, 3, vertex_blob->GetBufferPointer(),
                                         vertex_blob->GetBufferSize(),
                                         resources.input_layout.address()))) {
        return false;
    }

    resources.ready = true;
    return true;
}

bool ensureRenderTarget(ID3D11Device* device, IDXGISwapChain* swapchain) noexcept {
    ComRef<ID3D11Texture2D> backbuffer;
    if (FAILED(swapchain->GetBuffer(0, IID_ID3D11Texture2D,
                                    reinterpret_cast<void**>(backbuffer.address()))))
        return false;
    if (backbuffer.get() != resources.render_target_backbuffer) {
        resources.render_target.reset();
        if (FAILED(device->CreateRenderTargetView(backbuffer.get(), nullptr,
                                                  resources.render_target.address())))
            return false;
        resources.render_target_backbuffer = backbuffer.get();
    }
    return resources.render_target.get() != nullptr;
}

struct TextLine {
    char text[96];
};

void appendGpuLine(TextLine* lines, int& line_count) noexcept {
    if (!Runtime::instance().config().gpu)
        return;
    const GpuStats& gpu = gpuStats();
    if (gpu.available)
        std::snprintf(lines[line_count++].text, sizeof(lines[0].text), "GPU %.1f%%",
                      gpu.usage_percent);
    else
        std::snprintf(lines[line_count++].text, sizeof(lines[0].text), "GPU N/A");
}

} // namespace

namespace mh {

bool renderOverlay(IDXGISwapChain* swapchain) noexcept {
    if (!swapchain || !Runtime::instance().enabled())
        return false;
    const FontAtlas& atlas = mh::fontAtlas();

    DXGI_SWAP_CHAIN_DESC desc{};
    if (FAILED(swapchain->GetDesc(&desc)) || desc.BufferDesc.Width == 0 ||
        desc.BufferDesc.Height == 0)
        return false;

    ComRef<ID3D11Device> device;
    if (FAILED(swapchain->GetDevice(IID_ID3D11Device,
                                    reinterpret_cast<void**>(device.address()))))
        return false; // D3D12 or another backend: use the layered fallback.
    if (!createResources(device.get(), atlas) || !ensureRenderTarget(device.get(), swapchain))
        return false;

    const Config& config = Runtime::instance().config();
    const FrameStats& frame = Runtime::instance().frameStats();
    const SystemStats& system = Runtime::instance().systemStats();

    TextLine lines[5];
    int line_count = 0;
    if (config.fps)
        std::snprintf(lines[line_count++].text, sizeof(lines[0].text), "FPS %.1f", frame.fps);
    if (config.frametime) {
        std::snprintf(lines[line_count++].text, sizeof(lines[0].text), "Frame %.2f ms  p95 %.2f",
                      frame.avg_ms, frame.p95_ms);
    }
    if (config.cpu) {
        std::snprintf(lines[line_count++].text, sizeof(lines[0].text), "CPU %.1f%%",
                      system.cpu_percent);
    }
    if (config.ram) {
        std::snprintf(lines[line_count++].text, sizeof(lines[0].text), "RAM %.1f / %.1f GB",
                      system.ram_used / 1073741824.0, system.ram_total / 1073741824.0);
    }
    appendGpuLine(lines, line_count);
    if (line_count == 0)
        return false;

    Vertex vertices[kMaxVertices];
    int vertex_count = 0;
    const float screen_width = static_cast<float>(desc.BufferDesc.Width);
    const float screen_height = static_cast<float>(desc.BufferDesc.Height);
    const float white_u = static_cast<float>(FontAtlas::kSize - 1) / FontAtlas::kSize;
    const float full_u = 1.0f;

    float y = 10.0f;
    for (int line = 0; line < line_count; ++line) {
        const char* text = lines[line].text;
        float width = 0.0f;
        for (const char* p = text; *p; ++p) {
            const int index = static_cast<unsigned char>(*p) - FontAtlas::kFirstChar;
            if (index >= 0 && index < FontAtlas::kGlyphCount)
                width += atlas.glyphs[index].advance;
        }
        emitQuad(vertices, vertex_count, 6.0f, y, width + 10.0f,
                 atlas.line_height + 2.0f, white_u, white_u, full_u, full_u,
                 0.0f, 0.0f, 0.0f, 0.62f, screen_width, screen_height);

        float x = 10.0f;
        for (const char* p = text; *p; ++p) {
            const int index = static_cast<unsigned char>(*p) - FontAtlas::kFirstChar;
            if (index < 0 || index >= FontAtlas::kGlyphCount)
                continue;
            const FontGlyph& glyph = atlas.glyphs[index];
            if (glyph.width > 0.0f && glyph.height > 0.0f) {
                emitQuad(vertices, vertex_count, x + glyph.offset_x, y + glyph.offset_y,
                         glyph.width, glyph.height, glyph.u0, glyph.v0, glyph.u1, glyph.v1,
                         1.0f, 1.0f, 1.0f, 1.0f, screen_width, screen_height);
            }
            x += glyph.advance;
        }
        y += atlas.line_height;
    }

    ID3D11DeviceContext* context = resources.context.get();
    ID3D11RenderTargetView* old_target = nullptr;
    ID3D11BlendState* old_blend = nullptr;
    ID3D11DepthStencilState* old_depth = nullptr;
    ID3D11ShaderResourceView* old_shader_view = nullptr;
    ID3D11SamplerState* old_sampler = nullptr;
    float old_blend_factor[4]{};
    UINT old_blend_mask = 0;
    UINT old_depth_ref = 0;
    D3D11_VIEWPORT old_viewport{};
    UINT viewport_count = 1;

    context->OMGetRenderTargets(1, &old_target, nullptr);
    context->OMGetBlendState(&old_blend, old_blend_factor, &old_blend_mask);
    context->OMGetDepthStencilState(&old_depth, &old_depth_ref);
    context->PSGetShaderResources(0, 1, &old_shader_view);
    context->PSGetSamplers(0, 1, &old_sampler);
    context->RSGetViewports(&viewport_count, &old_viewport);

    ComRef<ID3D11RenderTargetView> keep_target(old_target);
    ComRef<ID3D11BlendState> keep_blend(old_blend);
    ComRef<ID3D11DepthStencilState> keep_depth(old_depth);
    ComRef<ID3D11ShaderResourceView> keep_shader_view(old_shader_view);
    ComRef<ID3D11SamplerState> keep_sampler(old_sampler);

    D3D11_VIEWPORT viewport{};
    viewport.Width = screen_width;
    viewport.Height = screen_height;
    viewport.MaxDepth = 1.0f;

    const UINT stride = sizeof(Vertex);
    const UINT offset = 0;
    ID3D11Buffer* vertex_buffer = resources.vertex_buffer.get();
    ID3D11ShaderResourceView* shader_view = resources.atlas_view.get();
    ID3D11SamplerState* sampler = resources.sampler.get();
    ID3D11RenderTargetView* target = resources.render_target.get();

    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (SUCCEEDED(context->Map(vertex_buffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        std::memcpy(mapped.pData, vertices, static_cast<std::size_t>(vertex_count) * sizeof(Vertex));
        context->Unmap(vertex_buffer, 0);

        context->OMSetRenderTargets(1, &target, nullptr);
        context->OMSetBlendState(resources.blend.get(), nullptr, 0xffffffff);
        context->OMSetDepthStencilState(nullptr, 0);
        context->RSSetViewports(1, &viewport);
        context->IASetInputLayout(resources.input_layout.get());
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->IASetVertexBuffers(0, 1, &vertex_buffer, &stride, &offset);
        context->VSSetShader(resources.vertex_shader.get(), nullptr, 0);
        context->PSSetShader(resources.pixel_shader.get(), nullptr, 0);
        context->PSSetShaderResources(0, 1, &shader_view);
        context->PSSetSamplers(0, 1, &sampler);
        context->Draw(static_cast<UINT>(vertex_count), 0);
        ++overlay_draws;
    }

    context->OMSetRenderTargets(1, &old_target, nullptr);
    context->OMSetBlendState(old_blend, old_blend_factor, old_blend_mask);
    context->OMSetDepthStencilState(old_depth, old_depth_ref);
    context->PSSetShaderResources(0, 1, &old_shader_view);
    context->PSSetSamplers(0, 1, &old_sampler);
    context->RSSetViewports(viewport_count, &old_viewport);
    return true;
}

unsigned overlayDrawCount() noexcept {
    return overlay_draws;
}

void shutdownOverlay() noexcept {
    releaseResources();
}

} // namespace mh
