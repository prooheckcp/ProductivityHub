#include <shiba/platform/app_icons.hpp>

#include <windows.h>
#include <objbase.h>
#include <shobjidl.h>
#include <wincodec.h>
#include <wrl/client.h>

#include "win/win_util.hpp"

using Microsoft::WRL::ComPtr;

namespace shiba::platform {

namespace {

struct ComScope {
  bool uninit = false;
  ComScope() {
    HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    // S_FALSE (already initialised) still needs a matching CoUninitialize;
    // RPC_E_CHANGED_MODE (thread is MTA) does not, and COM is usable anyway.
    uninit = SUCCEEDED(hr);
  }
  ~ComScope() {
    if (uninit) CoUninitialize();
  }
};

std::optional<std::vector<std::uint8_t>> encodePng(HBITMAP bitmap) {
  ComPtr<IWICImagingFactory> factory;
  if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))))
    return std::nullopt;
  ComPtr<IWICBitmap> source;
  // The shell hands back a 32-bit premultiplied-alpha DIB.
  if (FAILED(factory->CreateBitmapFromHBITMAP(bitmap, nullptr, WICBitmapUsePremultipliedAlpha, &source)))
    return std::nullopt;
  ComPtr<IWICFormatConverter> converter;
  if (FAILED(factory->CreateFormatConverter(&converter))) return std::nullopt;
  if (FAILED(converter->Initialize(source.Get(), GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0.0,
                                   WICBitmapPaletteTypeCustom)))
    return std::nullopt;
  UINT width = 0, height = 0;
  converter->GetSize(&width, &height);

  ComPtr<IStream> stream;
  if (FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &stream))) return std::nullopt;
  ComPtr<IWICBitmapEncoder> encoder;
  if (FAILED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder))) return std::nullopt;
  if (FAILED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache))) return std::nullopt;
  ComPtr<IWICBitmapFrameEncode> frame;
  ComPtr<IPropertyBag2> props;
  if (FAILED(encoder->CreateNewFrame(&frame, &props))) return std::nullopt;
  if (FAILED(frame->Initialize(props.Get()))) return std::nullopt;
  if (FAILED(frame->SetSize(width, height))) return std::nullopt;
  WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
  if (FAILED(frame->SetPixelFormat(&format))) return std::nullopt;
  if (FAILED(frame->WriteSource(converter.Get(), nullptr))) return std::nullopt;
  if (FAILED(frame->Commit()) || FAILED(encoder->Commit())) return std::nullopt;

  STATSTG stat{};
  if (FAILED(stream->Stat(&stat, STATFLAG_NONAME))) return std::nullopt;
  HGLOBAL global = nullptr;
  if (FAILED(GetHGlobalFromStream(stream.Get(), &global))) return std::nullopt;
  const auto size = static_cast<size_t>(stat.cbSize.QuadPart);
  const auto* data = static_cast<const std::uint8_t*>(GlobalLock(global));
  if (!data || size == 0) {
    if (data) GlobalUnlock(global);
    return std::nullopt;
  }
  std::vector<std::uint8_t> out(data, data + size);
  GlobalUnlock(global);
  return out;
}

}  // namespace

std::optional<std::vector<std::uint8_t>> appIconPng(const std::string& appPath) {
  if (appPath.empty()) return std::nullopt;
  ComScope com;
  const std::wstring path = detail::widen(appPath);
  ComPtr<IShellItemImageFactory> imageFactory;
  if (FAILED(SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(&imageFactory)))) return std::nullopt;
  HBITMAP bitmap = nullptr;
  SIZE size{kAppIconSize, kAppIconSize};
  if (FAILED(imageFactory->GetImage(size, SIIGBF_ICONONLY, &bitmap)) || !bitmap) return std::nullopt;
  auto png = encodePng(bitmap);
  DeleteObject(bitmap);
  return png;
}

}  // namespace shiba::platform
