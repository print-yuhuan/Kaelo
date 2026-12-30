#include "preview.hpp"

#include <windows.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Data.Pdf.h>
#include <d3d11.h>
#include <windows.data.pdf.interop.h>
#include <winrt/Windows.Storage.Streams.h>

#include <algorithm>
#include <chrono>
#include <cmath>

namespace kaelo {
namespace {
using namespace winrt::Windows::Data::Pdf;
using namespace winrt::Windows::Storage::Streams;

constexpr unsigned maxSide = 2048;

// The preview worker is MTA. Let it return even if Windows is still cancelling
// an unusually expensive PDF operation. All streams are owned by WinRT.
template<class Operation>
auto finish(const Operation& operation) {
    if (operation.wait_for(std::chrono::seconds(10)) == winrt::Windows::Foundation::AsyncStatus::Started) {
        operation.Cancel();
        throw winrt::hresult_error(HRESULT_FROM_WIN32(ERROR_TIMEOUT));
    }
    return operation.GetResults();
}

InMemoryRandomAccessStream inputStream(const std::vector<Byte>& data) {
    InMemoryRandomAccessStream stream;
    stream.Size(data.size());
    DataWriter writer(stream.GetOutputStreamAt(0));
    // Limit the writer's temporary buffer to 1 MiB.
    for (size_t pos = 0; pos < data.size();) {
        const auto count = uint32_t(std::min<size_t>(data.size() - pos, 1024 * 1024));
        writer.WriteBytes({data.data() + pos, count});
        if (writer.StoreAsync().get() != count) throw winrt::hresult_error(E_FAIL);
        pos += count;
    }
    writer.DetachStream();
    stream.Seek(0);
    return stream;
}

// Use an off-screen software surface. A second hardware device alongside
// EUI's OpenGL context can hang some display drivers during process exit.
std::vector<Byte> rasterPage(const PdfPage& page, UINT w, UINT h) {
    using winrt::check_hresult;
    using winrt::com_ptr;
    com_ptr<ID3D11Device> device;
    com_ptr<ID3D11DeviceContext> context;
    check_hresult(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,
        D3D11_CREATE_DEVICE_BGRA_SUPPORT,nullptr,0,D3D11_SDK_VERSION,device.put(),nullptr,context.put()));
    com_ptr<IPdfRendererNative> renderer;
    check_hresult(PdfCreateRenderer(device.as<IDXGIDevice>().get(),renderer.put()));
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width=w; desc.Height=h;
    desc.MipLevels=desc.ArraySize=desc.SampleDesc.Count=1;
    desc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.BindFlags=D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    com_ptr<ID3D11Texture2D> surface, staging;
    check_hresult(device->CreateTexture2D(&desc,nullptr,surface.put()));
    auto params=PdfRenderParams(sc_PdfRenderParamsDefaultSrcRect,w,h);
    check_hresult(renderer->RenderPageToSurface(page.as<::IUnknown>().get(),
        surface.as<IDXGISurface>().get(),{},&params));
    desc.BindFlags=0;
    desc.Usage=D3D11_USAGE_STAGING;
    desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    check_hresult(device->CreateTexture2D(&desc,nullptr,staging.put()));
    context->CopyResource(staging.get(),surface.get());
    std::vector<Byte> pixels(size_t(w)*h*4);
    D3D11_MAPPED_SUBRESOURCE mapped{};
    check_hresult(context->Map(staging.get(),0,D3D11_MAP_READ,0,&mapped));
    for (UINT y=0; y<h; ++y) {
        const Byte* src=static_cast<const Byte*>(mapped.pData)+y*mapped.RowPitch;
        auto dst=pixels.data()+y*w*4;
        for (UINT x=0; x<w*4; x+=4) {
            dst[x]=src[x+2]; dst[x+1]=src[x+1]; dst[x+2]=src[x]; dst[x+3]=255;
        }
    }
    context->Unmap(staging.get(),0);
    return pixels;
}
}

void previewPdf(const File& file, const std::vector<Byte>& data, unsigned page, Preview& out) {
    out.kind = PreviewKind::Binary;
    out.format = L"PDF";
    out.text.clear();
    out.rgba.clear();
    out.width = out.height = out.originalWidth = out.originalHeight = 0;
    out.page = 0;
    out.pageCount = 1;
    if (file.size > previewInputLimit || data.size() > previewInputLimit) {
        out.message = L"PDF 超过 32 MiB，无法预览。";
        return;
    }
    if (data.empty() || data.size() != file.size) {
        out.message = L"PDF 数据不完整，无法预览。";
        return;
    }

    // The worker uses a short-lived COM apartment. Release C++/WinRT's
    // cached activation factories before the worker calls CoUninitialize.
    struct ReleaseFactories {
        ~ReleaseFactories() { winrt::clear_factory_cache(); }
    } releaseFactories;
    out.message = L"无法读取 PDF，文件可能已损坏。";
    try {
        const auto input = inputStream(data);
        const auto document = finish(PdfDocument::LoadFromStreamAsync(input));
        if (document.IsPasswordProtected()) {
            out.message = L"PDF 受密码保护，无法预览。";
            return;
        }
        const auto count = document.PageCount();
        if (!count || page >= count) {
            out.message = L"PDF 中没有指定的页面。";
            return;
        }
        const auto current = document.GetPage(page);
        const auto size = current.Size();
        if (!std::isfinite(size.Width) || !std::isfinite(size.Height) || size.Width <= 0 || size.Height <= 0) {
            out.message = L"PDF 页面尺寸无效。";
            return;
        }

        const double scale = double(maxSide) / std::max(size.Width, size.Height);
        const UINT w=std::clamp(UINT(std::lround(size.Width*scale)),1u,maxSide);
        const UINT h=std::clamp(UINT(std::lround(size.Height*scale)),1u,maxSide);
        out.message = L"无法渲染此 PDF 页面。";
        auto pixels=rasterPage(current,w,h);
        current.Close();
        out.rgba=std::move(pixels);
        out.width = out.originalWidth = int(w);
        out.height = out.originalHeight = int(h);
        out.page = page;
        out.pageCount = count;
        out.kind = PreviewKind::Pdf;
        out.message.clear();
    } catch (const winrt::hresult_error& error) {
        const auto code = error.code().value;
        if (code == HRESULT_FROM_WIN32(ERROR_WRONG_PASSWORD))
            out.message = L"PDF 受密码保护，无法预览。";
        else if (code == HRESULT_FROM_WIN32(ERROR_TIMEOUT))
            out.message = L"PDF 预览超时。";
        else if (code == REGDB_E_CLASSNOTREG)
            out.message = L"系统的 PDF 预览组件不可用。";
    } catch (const std::bad_alloc&) {
        out.message = L"内存不足，无法预览 PDF。";
    }
}
}
