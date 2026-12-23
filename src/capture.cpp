#include "capture.h"

#include <d3d11.h>
#include <dxgi.h>
#include <roapi.h>
#include <winstring.h>
#include <eventtoken.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <memory>
#include <string>
#include <utility>

// d3d11.dll exports this helper, but MinGW's d3d11 headers do not declare it.
extern "C" HRESULT WINAPI CreateDirect3D11DeviceFromDXGIDevice(
    IDXGIDevice* dxgiDevice, IInspectable** graphicsDevice);

// COM implementations live in Windows DLLs. External linkage prevents GCC
// from treating the interface hierarchy as closed and folding virtual calls.
namespace wgc_detail {

// ---------------------------------------------------------------------------
// Minimal raw COM ABI declarations for Windows.Graphics.Capture.
// Method order and signatures mirror the Windows SDK / WIDL metadata; all
// interfaces derive from IInspectable, so the first six vtable slots are
// IUnknown (3) + IInspectable (3).
// ---------------------------------------------------------------------------

constexpr GUID kIID_IUnknown{
    0x00000000, 0x0000, 0x0000, {0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
constexpr GUID kIID_IAgileObject{
    0x94ea2b94, 0xe9cc, 0x49e0, {0xc0, 0xff, 0xee, 0x64, 0xca, 0x8f, 0x5b, 0x90}};
constexpr GUID kIID_IDirect3DDevice{
    0xa37624ab, 0x8d5f, 0x4650, {0x9d, 0x3e, 0x9e, 0xae, 0x3d, 0x9b, 0xc6, 0x70}};
constexpr GUID kIID_IDirect3DSurface{
    0x0bf4a146, 0x13c1, 0x4694, {0xbe, 0xe3, 0x7a, 0xbf, 0x15, 0xea, 0xf5, 0x86}};
constexpr GUID kIID_IGraphicsCaptureItem{
    0x79c3f95b, 0x31f7, 0x4ec2, {0xa4, 0x64, 0x63, 0x2e, 0xf5, 0xd3, 0x07, 0x60}};
constexpr GUID kIID_IGraphicsCaptureItemInterop{
    0x3628e81b, 0x3cac, 0x4c60, {0xb7, 0xf4, 0x23, 0xce, 0x0e, 0x0c, 0x33, 0x56}};
constexpr GUID kIID_IGraphicsCaptureItemClosedHandler{
    0xe9c610c0, 0xa68c, 0x5bd9, {0x80, 0x21, 0x85, 0x89, 0x34, 0x6e, 0xee, 0xe2}};
constexpr GUID kIID_IDirect3D11CaptureFramePool{
    0x24eb6d22, 0x1975, 0x422e, {0x82, 0xe7, 0x78, 0x0d, 0xbd, 0x8d, 0xdf, 0x24}};
constexpr GUID kIID_IDirect3D11CaptureFramePoolStatics{
    0x7784056a, 0x67aa, 0x4d53, {0xae, 0x54, 0x10, 0x88, 0xd5, 0xa8, 0xca, 0x21}};
constexpr GUID kIID_IDirect3D11CaptureFramePoolStatics2{
    0x589b103f, 0x6bbc, 0x5df5, {0xa9, 0x91, 0x02, 0xe2, 0x8b, 0x3b, 0x66, 0xd5}};
constexpr GUID kIID_IDirect3D11CaptureFrame{
    0xfa50c623, 0x38da, 0x4b32, {0xac, 0xf3, 0xfa, 0x97, 0x34, 0xad, 0x80, 0x0e}};
constexpr GUID kIID_IGraphicsCaptureSession{
    0x814e42a9, 0xf70f, 0x4ad7, {0x93, 0x9b, 0xfd, 0xdc, 0xc6, 0xeb, 0x88, 0x0d}};
constexpr GUID kIID_IGraphicsCaptureSession2{
    0x2c39ae40, 0x7d2e, 0x5044, {0x80, 0x4e, 0x8b, 0x67, 0x99, 0xd4, 0xcf, 0x9e}};
constexpr GUID kIID_IGraphicsCaptureSession3{
    0xf2cdd966, 0x22ae, 0x5ea1, {0x95, 0x96, 0x3a, 0x28, 0x93, 0x44, 0xc3, 0xbe}};
constexpr GUID kIID_IGraphicsCaptureSessionStatics{
    0x2224a540, 0x5974, 0x49aa, {0xb2, 0x32, 0x08, 0x82, 0x53, 0x6f, 0x4c, 0xb5}};
constexpr GUID kIID_IDirect3DDxgiInterfaceAccess{
    0xa9b3d012, 0x3df2, 0x4ee3, {0xb8, 0xd1, 0x86, 0x95, 0xf4, 0x57, 0xd3, 0xc1}};
constexpr GUID kIID_ID3D11Texture2D{
    0x6f15aaf2, 0xd208, 0x4e89, {0x9a, 0xb4, 0x48, 0x95, 0x35, 0xd3, 0x4f, 0x9c}};
constexpr GUID kIID_IDXGIDevice{
    0x54ec77fa, 0x1377, 0x44e6, {0x8c, 0x32, 0x88, 0xfd, 0x5f, 0x44, 0xc8, 0x4c}};

namespace abi {

struct SizeInt32 {
    INT32 Width;
    INT32 Height;
};

struct IDirect3DDevice : IInspectable {};
struct IDirect3DSurface : IInspectable {};

struct IGraphicsCaptureItem : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_DisplayName(HSTRING* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Size(SizeInt32* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_Closed(IUnknown* handler,
                                                 EventRegistrationToken* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_Closed(EventRegistrationToken token) = 0;
};

struct IGraphicsCaptureItemInterop : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE CreateForWindow(HWND window, REFIID iid, void** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateForMonitor(HMONITOR monitor, REFIID iid,
                                                       void** result) = 0;
};

struct IGraphicsCaptureSession : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE StartCapture() = 0;
};

struct IGraphicsCaptureSession2 : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_IsCursorCaptureEnabled(unsigned char* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsCursorCaptureEnabled(unsigned char value) = 0;
};

struct IGraphicsCaptureSession3 : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_IsBorderRequired(unsigned char* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsBorderRequired(unsigned char value) = 0;
};

struct IGraphicsCaptureSessionStatics : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE IsSupported(unsigned char* result) = 0;
};

struct IDirect3D11CaptureFrame : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Surface(IDirect3DSurface** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_SystemRelativeTime(INT64* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_ContentSize(SizeInt32* value) = 0;
};

struct IDirect3D11CaptureFramePool : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE Recreate(IDirect3DDevice* device, INT32 pixel_format,
                                               INT32 number_of_buffers, SizeInt32 size) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryGetNextFrame(IDirect3D11CaptureFrame** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_FrameArrived(IUnknown* handler,
                                                       EventRegistrationToken* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_FrameArrived(EventRegistrationToken token) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateCaptureSession(IGraphicsCaptureItem* item,
                                                           IGraphicsCaptureSession** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_DispatcherQueue(IUnknown** value) = 0;
};

struct IDirect3D11CaptureFramePoolStatics : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE Create(IDirect3DDevice* device, INT32 pixel_format,
                                             INT32 number_of_buffers, SizeInt32 size,
                                             IDirect3D11CaptureFramePool** result) = 0;
};

struct IDirect3D11CaptureFramePoolStatics2 : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE CreateFreeThreaded(IDirect3DDevice* device,
                                                         INT32 pixel_format,
                                                         INT32 number_of_buffers, SizeInt32 size,
                                                         IDirect3D11CaptureFramePool** result) = 0;
};

struct IDirect3DDxgiInterfaceAccess : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetInterface(REFIID iid, void** p) = 0;
};

}  // namespace abi

constexpr INT32 kPixelFormatBgra8 = 87;  // Windows.Graphics.DirectX.DirectXPixelFormat
constexpr INT32 kBufferCount = 2;
constexpr int kMaxDrainPerPoll = 4;

// ---------------------------------------------------------------------------
// Small helpers
// ---------------------------------------------------------------------------

template <typename T>
class ComPtr {
public:
    ComPtr() = default;
    ~ComPtr() { reset(); }
    ComPtr(const ComPtr&) = delete;
    ComPtr& operator=(const ComPtr&) = delete;
    ComPtr(ComPtr&& other) noexcept : p_(other.p_) { other.p_ = nullptr; }
    ComPtr& operator=(ComPtr&& other) noexcept {
        if (this != &other) {
            reset();
            p_ = other.p_;
            other.p_ = nullptr;
        }
        return *this;
    }

    T* get() const noexcept { return p_; }
    T* operator->() const noexcept { return p_; }
    explicit operator bool() const noexcept { return p_ != nullptr; }

    // Returns the address of the raw pointer for use as a COM out-parameter.
    // Any previously held reference is released first.
    T** put() noexcept {
        reset();
        return &p_;
    }
    void** put_void() noexcept { return reinterpret_cast<void**>(put()); }

    void reset() noexcept {
        if (p_) {
            p_->Release();
            p_ = nullptr;
        }
    }

private:
    T* p_ = nullptr;
};

std::string hr_text(HRESULT hr) {
    char hex[24];
    std::snprintf(hex, sizeof(hex), "0x%08lX", static_cast<unsigned long>(hr));
    std::string text = hex;
    char* message = nullptr;
    const DWORD n = FormatMessageA(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr, static_cast<DWORD>(hr), MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
        reinterpret_cast<LPSTR>(&message), 0, nullptr);
    if (n && message) {
        std::string detail(message, n);
        LocalFree(message);
        while (!detail.empty() &&
               (detail.back() == '\r' || detail.back() == '\n' || detail.back() == ' ' ||
                detail.back() == '.')) {
            detail.pop_back();
        }
        if (!detail.empty()) {
            text += " (";
            text += detail;
            text += ")";
        }
    }
    return text;
}

class HString {
public:
    explicit HString(const wchar_t* value) {
        hr_ = WindowsCreateString(value, static_cast<UINT32>(std::wcslen(value)), &h_);
    }
    ~HString() {
        if (h_) WindowsDeleteString(h_);
    }
    HString(const HString&) = delete;
    HString& operator=(const HString&) = delete;

    HSTRING get() const noexcept { return h_; }
    HRESULT hr() const noexcept { return hr_; }

private:
    HSTRING h_ = nullptr;
    HRESULT hr_ = E_OUTOFMEMORY;
};

template <typename T>
HRESULT activation_factory(const wchar_t* class_name, REFIID iid, ComPtr<T>& out) {
    HString name(class_name);
    if (FAILED(name.hr())) return name.hr();
    return RoGetActivationFactory(name.get(), iid, out.put_void());
}

// Raw COM delegate for IGraphicsCaptureItem::Closed. It is agile (only touches
// an atomic flag) so DWM may invoke it from any thread.
struct ClosedHandler final {
    LONG refs = 1;
    std::shared_ptr<std::atomic<bool>> closed;

    virtual HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) {
        if (!ppv) return E_POINTER;
        *ppv = nullptr;
        if (IsEqualGUID(riid, kIID_IUnknown) || IsEqualGUID(riid, kIID_IAgileObject) ||
            IsEqualGUID(riid, kIID_IGraphicsCaptureItemClosedHandler)) {
            *ppv = static_cast<void*>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
    }

    virtual ULONG STDMETHODCALLTYPE AddRef() {
        return static_cast<ULONG>(InterlockedIncrement(&refs));
    }

    virtual ULONG STDMETHODCALLTYPE Release() {
        const LONG remaining = InterlockedDecrement(&refs);
        if (remaining == 0) delete this;
        return static_cast<ULONG>(remaining);
    }

    virtual HRESULT STDMETHODCALLTYPE Invoke(IUnknown* /*sender*/, IUnknown* /*args*/) {
        if (closed) closed->store(true, std::memory_order_release);
        return S_OK;
    }
};

HRESULT create_d3d11_device(ComPtr<ID3D11Device>& device, ComPtr<ID3D11DeviceContext>& context) {
    const D3D_FEATURE_LEVEL levels[] = {
        D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1,
        D3D_FEATURE_LEVEL_10_0};
    const UINT level_count = static_cast<UINT>(sizeof(levels) / sizeof(levels[0]));
    const UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;

    auto create = [&](D3D_DRIVER_TYPE driver) -> HRESULT {
        device.reset();
        context.reset();
        HRESULT hr = D3D11CreateDevice(nullptr, driver, nullptr, flags, levels, level_count,
                                       D3D11_SDK_VERSION, device.put(), nullptr, context.put());
        if (hr == E_INVALIDARG) {
            // The runtime does not know D3D_FEATURE_LEVEL_11_1; retry without it.
            hr = D3D11CreateDevice(nullptr, driver, nullptr, flags, levels + 1, level_count - 1,
                                   D3D11_SDK_VERSION, device.put(), nullptr, context.put());
        }
        return hr;
    };

    HRESULT hr = create(D3D_DRIVER_TYPE_HARDWARE);
    if (FAILED(hr)) hr = create(D3D_DRIVER_TYPE_WARP);
    if (FAILED(hr)) return hr;
    if (!device || !context) return E_FAIL;
    return S_OK;
}

}  // namespace

// ---------------------------------------------------------------------------
// Capture::Impl
// ---------------------------------------------------------------------------

using namespace wgc_detail;
struct Capture::Impl {
    HWND hwnd = nullptr;
    DWORD pid = 0;
    bool running = false;
    bool com_initialized = false;
    DWORD com_thread = 0;
    std::string error;
    std::shared_ptr<std::atomic<bool>> item_closed =
        std::make_shared<std::atomic<bool>>(false);

    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<IDXGIDevice> dxgi_device;
    ComPtr<abi::IDirect3DDevice> winrt_device;
    ComPtr<abi::IGraphicsCaptureItem> item;
    ComPtr<abi::IGraphicsCaptureSession> session;
    ComPtr<abi::IDirect3D11CaptureFramePool> pool;

    ClosedHandler* closed_handler = nullptr;
    EventRegistrationToken closed_token{};
    bool has_closed_token = false;

    abi::SizeInt32 pool_size{0, 0};
    bool have_timestamp = false;
    INT64 last_timestamp = 0;

    ComPtr<ID3D11Texture2D> staging;
    int staging_width = 0;
    int staging_height = 0;

    ~Impl() { teardown(); }

    void teardown();
    bool start(HWND game);
    bool poll(std::vector<unsigned char>& bgra, int& width, int& height);

    void fail(std::string message) {
        error = std::move(message);
        running = false;
    }
    void fail_hr(const char* what, HRESULT hr) {
        fail(std::string(what) + " (HRESULT " + hr_text(hr) + ")");
    }
};

void Capture::Impl::teardown() {
    running = false;

    if (item && has_closed_token) {
        item->remove_Closed(closed_token);
        has_closed_token = false;
    }
    if (closed_handler) {
        closed_handler->Release();
        closed_handler = nullptr;
    }

    staging.reset();
    staging_width = 0;
    staging_height = 0;
    pool.reset();
    session.reset();
    item.reset();
    winrt_device.reset();
    dxgi_device.reset();
    context.reset();
    device.reset();

    pool_size = {0, 0};
    have_timestamp = false;
    last_timestamp = 0;
    hwnd = nullptr;
    pid = 0;

    if (com_initialized) {
        // RoUninitialize is per-thread; only balance it on the thread that
        // initialized the apartment.
        if (com_thread == GetCurrentThreadId()) RoUninitialize();
        com_initialized = false;
        com_thread = 0;
    }
}

bool Capture::Impl::start(HWND game) {
    teardown();
    error.clear();
    item_closed->store(false, std::memory_order_release);

    if (!game || !IsWindow(game)) {
        error = "Invalid game window (HWND is null or destroyed)";
        return false;
    }
    DWORD game_pid = 0;
    if (GetWindowThreadProcessId(game, &game_pid) == 0 || game_pid == 0) {
        error = "Failed to query the game window's process (HRESULT 0x" +
                [] {
                    char b[16];
                    std::snprintf(b, sizeof(b), "%08lX",
                                  static_cast<unsigned long>(GetLastError()));
                    return std::string(b);
                }() +
                ")";
        return false;
    }

    // COM / WinRT apartment. If the thread is already in an STA, keep using it;
    // the free-threaded frame pool does not need a DispatcherQueue.
    HRESULT hr = RoInitialize(RO_INIT_MULTITHREADED);
    if (SUCCEEDED(hr)) {
        com_initialized = true;
        com_thread = GetCurrentThreadId();
    } else if (hr != RPC_E_CHANGED_MODE) {
        error = "RoInitialize failed (HRESULT " + hr_text(hr) + ")";
        return false;
    }

    // WGC is only present on Windows 10 1903+ (and Server 2019+).
    {
        ComPtr<abi::IGraphicsCaptureSessionStatics> statics;
        hr = activation_factory(L"Windows.Graphics.Capture.GraphicsCaptureSession",
                                kIID_IGraphicsCaptureSessionStatics, statics);
        if (FAILED(hr)) {
            error = "Windows Graphics Capture is unavailable; Windows 10 1903 or later is "
                    "required (HRESULT " +
                    hr_text(hr) + ")";
            return false;
        }
        unsigned char supported = 0;
        hr = statics->IsSupported(&supported);
        if (FAILED(hr)) {
            fail_hr("GraphicsCaptureSession.IsSupported failed", hr);
            return false;
        }
        if (!supported) {
            fail("Windows Graphics Capture is not supported on this system");
            return false;
        }
    }

    // Direct3D 11 device with BGRA support, wrapped as a WinRT IDirect3DDevice.
    hr = create_d3d11_device(device, context);
    if (FAILED(hr)) {
        fail_hr("D3D11CreateDevice failed", hr);
        return false;
    }
    hr = device->QueryInterface(kIID_IDXGIDevice, dxgi_device.put_void());
    if (FAILED(hr) || !dxgi_device) {
        fail_hr("ID3D11Device does not expose IDXGIDevice", hr);
        return false;
    }
    {
        ComPtr<IInspectable> inspectable_device;
        hr = CreateDirect3D11DeviceFromDXGIDevice(dxgi_device.get(), inspectable_device.put());
        if (FAILED(hr) || !inspectable_device) {
            fail_hr("CreateDirect3D11DeviceFromDXGIDevice failed", hr);
            return false;
        }
        hr = inspectable_device->QueryInterface(kIID_IDirect3DDevice, winrt_device.put_void());
        if (FAILED(hr) || !winrt_device) {
            fail_hr("Failed to obtain IDirect3DDevice", hr);
            return false;
        }
    }

    // Capture item restricted to this exact top-level window.
    {
        ComPtr<abi::IGraphicsCaptureItemInterop> interop;
        hr = activation_factory(L"Windows.Graphics.Capture.GraphicsCaptureItem",
                                kIID_IGraphicsCaptureItemInterop, interop);
        if (FAILED(hr) || !interop) {
            fail_hr("Failed to activate GraphicsCaptureItem interop", hr);
            return false;
        }
        hr = interop->CreateForWindow(game, kIID_IGraphicsCaptureItem, item.put_void());
        if (FAILED(hr) || !item) {
            fail_hr("IGraphicsCaptureItemInterop::CreateForWindow failed", hr);
            return false;
        }
    }

    abi::SizeInt32 size{0, 0};
    hr = item->get_Size(&size);
    if (FAILED(hr)) {
        fail_hr("IGraphicsCaptureItem::get_Size failed", hr);
        return false;
    }
    if (size.Width <= 0 || size.Height <= 0) {
        fail("Game window has zero size (is it minimized?)");
        return false;
    }

    // Optional Closed notification. Failure is non-fatal: poll() also checks
    // IsWindow() and the owning process id.
    closed_handler = new (std::nothrow) ClosedHandler();
    if (closed_handler) {
        closed_handler->closed = item_closed;
        hr = item->add_Closed(reinterpret_cast<IUnknown*>(closed_handler), &closed_token);
        if (SUCCEEDED(hr)) {
            has_closed_token = true;
        } else {
            closed_handler->Release();
            closed_handler = nullptr;
        }
    }

    // Free-threaded pool so TryGetNextFrame can be polled without a
    // DispatcherQueue or FrameArrived callback.
    {
        ComPtr<abi::IDirect3D11CaptureFramePoolStatics2> statics2;
        hr = activation_factory(L"Windows.Graphics.Capture.Direct3D11CaptureFramePool",
                                kIID_IDirect3D11CaptureFramePoolStatics2, statics2);
        if (SUCCEEDED(hr) && statics2) {
            hr = statics2->CreateFreeThreaded(winrt_device.get(), kPixelFormatBgra8, kBufferCount,
                                              size, pool.put());
        } else {
            ComPtr<abi::IDirect3D11CaptureFramePoolStatics> statics;
            hr = activation_factory(L"Windows.Graphics.Capture.Direct3D11CaptureFramePool",
                                    kIID_IDirect3D11CaptureFramePoolStatics, statics);
            if (SUCCEEDED(hr) && statics) {
                hr = statics->Create(winrt_device.get(), kPixelFormatBgra8, kBufferCount, size,
                                     pool.put());
            }
        }
        if (FAILED(hr) || !pool) {
            fail_hr("Failed to create Direct3D11CaptureFramePool", hr);
            return false;
        }
    }
    pool_size = size;

    hr = pool->CreateCaptureSession(item.get(), session.put());
    if (FAILED(hr) || !session) {
        fail_hr("Direct3D11CaptureFramePool::CreateCaptureSession failed", hr);
        return false;
    }

    // No cursor and, where supported (Windows 11), no yellow capture border.
    {
        ComPtr<abi::IGraphicsCaptureSession2> session2;
        if (SUCCEEDED(session->QueryInterface(kIID_IGraphicsCaptureSession2,
                                              session2.put_void()))) {
            (void)session2->put_IsCursorCaptureEnabled(0);
        }
    }
    {
        ComPtr<abi::IGraphicsCaptureSession3> session3;
        if (SUCCEEDED(session->QueryInterface(kIID_IGraphicsCaptureSession3,
                                              session3.put_void()))) {
            (void)session3->put_IsBorderRequired(0);
        }
    }

    hr = session->StartCapture();
    if (FAILED(hr)) {
        fail_hr("IGraphicsCaptureSession::StartCapture failed", hr);
        return false;
    }

    hwnd = game;
    pid = game_pid;
    have_timestamp = false;
    last_timestamp = 0;
    running = true;
    return true;
}

bool Capture::Impl::poll(std::vector<unsigned char>& bgra, int& width, int& height) {
    if (!running || !pool) return false;

    if (item_closed->load(std::memory_order_acquire)) {
        fail("Game window was closed");
        return false;
    }
    if (!hwnd || !IsWindow(hwnd)) {
        fail("Game window is no longer valid");
        return false;
    }
    DWORD current_pid = 0;
    GetWindowThreadProcessId(hwnd, &current_pid);
    if (current_pid == 0 || (pid != 0 && current_pid != pid)) {
        fail("Game window handle was destroyed or reused by another process");
        return false;
    }

    // Drain queued frames and keep only the newest one, discarding stale frames
    // that arrived while the consumer was busy. Bounded so this never blocks.
    ComPtr<abi::IDirect3D11CaptureFrame> frame;
    for (int i = 0; i < kMaxDrainPerPoll; ++i) {
        ComPtr<abi::IDirect3D11CaptureFrame> next;
        HRESULT hr = pool->TryGetNextFrame(next.put());
        if (FAILED(hr)) {
            fail_hr("Direct3D11CaptureFramePool::TryGetNextFrame failed", hr);
            return false;
        }
        if (!next) break;
        frame = std::move(next);
    }
    if (!frame) return false;  // no new frame since last poll

    abi::SizeInt32 size{0, 0};
    HRESULT hr = frame->get_ContentSize(&size);
    if (FAILED(hr)) {
        fail_hr("Direct3D11CaptureFrame::get_ContentSize failed", hr);
        return false;
    }
    if (size.Width <= 0 || size.Height <= 0) return false;  // transient (minimized)

    if (size.Width != pool_size.Width || size.Height != pool_size.Height) {
        // Window was resized. Drop this frame and rebuild the pool at the new
        // size; the next poll picks up a frame produced at that size.
        frame.reset();
        hr = pool->Recreate(winrt_device.get(), kPixelFormatBgra8, kBufferCount, size);
        if (FAILED(hr)) {
            fail_hr("Failed to resize Direct3D11CaptureFramePool", hr);
            return false;
        }
        pool_size = size;
        staging.reset();
        staging_width = 0;
        staging_height = 0;
        have_timestamp = false;
        last_timestamp = 0;
        return false;
    }

    INT64 timestamp = 0;
    hr = frame->get_SystemRelativeTime(&timestamp);
    if (FAILED(hr)) {
        fail_hr("Direct3D11CaptureFrame::get_SystemRelativeTime failed", hr);
        return false;
    }
    if (timestamp != 0 && have_timestamp && timestamp <= last_timestamp) {
        return false;  // stale / duplicate frame
    }

    ComPtr<abi::IDirect3DSurface> surface;
    hr = frame->get_Surface(surface.put());
    if (FAILED(hr) || !surface) {
        fail_hr("Direct3D11CaptureFrame::get_Surface failed", hr);
        return false;
    }

    ComPtr<abi::IDirect3DDxgiInterfaceAccess> dxgi_access;
    hr = surface->QueryInterface(kIID_IDirect3DDxgiInterfaceAccess, dxgi_access.put_void());
    if (FAILED(hr) || !dxgi_access) {
        fail_hr("Frame surface does not expose IDirect3DDxgiInterfaceAccess", hr);
        return false;
    }

    ComPtr<ID3D11Texture2D> texture;
    hr = dxgi_access->GetInterface(kIID_ID3D11Texture2D, texture.put_void());
    if (FAILED(hr) || !texture) {
        fail_hr("Failed to obtain ID3D11Texture2D from frame surface", hr);
        return false;
    }

    D3D11_TEXTURE2D_DESC desc{};
    texture->GetDesc(&desc);
    const UINT w = static_cast<UINT>(size.Width);
    const UINT h = static_cast<UINT>(size.Height);
    if (desc.Width < w || desc.Height < h) {
        // During a resize WGC can deliver the new content size on an old
        // texture. Discard this frame rather than stopping the entire session.
        return false;
    }
    if (desc.Format != DXGI_FORMAT_B8G8R8A8_UNORM) {
        fail("Captured frame texture is not BGRA8");
        return false;
    }

    if (!staging || staging_width != size.Width || staging_height != size.Height) {
        D3D11_TEXTURE2D_DESC staging_desc{};
        staging_desc.Width = w;
        staging_desc.Height = h;
        staging_desc.MipLevels = 1;
        staging_desc.ArraySize = 1;
        staging_desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        staging_desc.SampleDesc.Count = 1;
        staging_desc.SampleDesc.Quality = 0;
        staging_desc.Usage = D3D11_USAGE_STAGING;
        staging_desc.BindFlags = 0;
        staging_desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        staging_desc.MiscFlags = 0;

        staging.reset();
        staging_width = 0;
        staging_height = 0;
        hr = device->CreateTexture2D(&staging_desc, nullptr, staging.put());
        if (FAILED(hr) || !staging) {
            fail_hr("Failed to create BGRA8 staging texture", hr);
            return false;
        }
        staging_width = size.Width;
        staging_height = size.Height;
    }

    const size_t row_bytes = static_cast<size_t>(w) * 4;
    bgra.resize(row_bytes * static_cast<size_t>(h));

    context->CopyResource(staging.get(), texture.get());
    D3D11_MAPPED_SUBRESOURCE mapped{};
    hr = context->Map(staging.get(), 0, D3D11_MAP_READ, 0, &mapped);
    if (FAILED(hr)) {
        const HRESULT removed = device->GetDeviceRemovedReason();
        if (FAILED(removed)) {
            fail_hr("D3D11 device removed during frame readback", removed);
        } else {
            fail_hr("ID3D11DeviceContext::Map failed", hr);
        }
        return false;
    }

    if (!mapped.pData || mapped.RowPitch < row_bytes) {
        context->Unmap(staging.get(), 0);
        fail("Mapped frame has an invalid row pitch");
        return false;
    }

    const unsigned char* src = static_cast<const unsigned char*>(mapped.pData);
    unsigned char* dst = bgra.data();
    for (UINT y = 0; y < h; ++y) {
        std::memcpy(dst + static_cast<size_t>(y) * row_bytes,
                    src + static_cast<size_t>(y) * mapped.RowPitch, row_bytes);
    }
    context->Unmap(staging.get(), 0);

    width = size.Width;
    height = size.Height;
    last_timestamp = timestamp;
    if (timestamp != 0) have_timestamp = true;
    return true;
}

// ---------------------------------------------------------------------------
// Capture
// ---------------------------------------------------------------------------

Capture::Capture() : impl_(std::make_unique<Impl>()) {}
Capture::~Capture() = default;

bool Capture::start(HWND game) {
    // Release stack-local WinRT interfaces before tearing down the apartment.
    if (impl_->start(game)) return true;
    impl_->teardown();
    return false;
}

bool Capture::poll(std::vector<unsigned char>& bgra, int& width, int& height) {
    if (!impl_->running) return false;
    bool fresh = impl_->poll(bgra, width, height);
    if (!impl_->running) impl_->teardown();
    return fresh;
}

std::string Capture::error() const {
    return impl_->error;
}
