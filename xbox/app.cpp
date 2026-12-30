// app.cpp: Brute Force (static recompilation) as an Xbox One app in developer mode.
// The game, its Direct3D 8 layer and its kernel are the PC build's own object files; this file gives them a window,
// a swap chain, the controller, memory at fixed addresses and files on a USB drive the way an app may have them.
// Licensed under the GNU General Public License version 3, like the port.
#define NOMINMAX
#define _CRT_SECURE_NO_WARNINGS
#include <winsock2.h>
#include <ws2ipdef.h>
#include <unknwn.h>
#include <windows.h>
#include <fileapifromapp.h>
#include <d3d11_1.h>
#include <dxgi1_3.h>
#include <d3dcompiler.h>
#include <xinput.h>
#include <io.h>
#include <fcntl.h>
#include <winrt/Windows.ApplicationModel.Activation.h>
#include <winrt/Windows.ApplicationModel.Core.h>
#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Gaming.Input.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.Storage.Search.h>
#include <winrt/Windows.System.Display.h>
#include <winrt/Windows.System.h>
#include <winrt/Windows.UI.Core.h>
#include <winrt/Windows.UI.ViewManagement.h>
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "vfs.h"
namespace fs = std::filesystem;
using namespace winrt::Windows::ApplicationModel::Core;
using namespace winrt::Windows::Gaming::Input;
using namespace winrt::Windows::UI::Core;

extern "C" int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int);   // the PC program's start (src/main.c)

static winrt::agile_ref<CoreWindow> g_window{ nullptr };
static std::atomic<bool> g_visible{ true };
static HWND const kWindow = (HWND)0x5454;   // the game only hands it back to us

// ---------------------------------------------------------------- files
// The plain calls reach the app's own folders, the ...FromApp ones also a USB drive, but slowly.
static bool usb(const wchar_t* p) {
	if (!p) return false;
	if (!wcsncmp(p, L"\\\\?\\", 4)) p += 4;
	const wchar_t c = towupper(p[0]);
	return p[0] && p[1] == L':' && c >= L'D' && c != L'S' && c != L'U';
}
static std::wstring wide(const char* p) {
	std::wstring w(MultiByteToWideChar(CP_ACP, 0, p, -1, nullptr, 0), 0);
	if (!w.empty()) { MultiByteToWideChar(CP_ACP, 0, p, -1, w.data(), (int)w.size()); w.pop_back(); }
	return w;
}
static std::wstring back(const wchar_t* p) { std::wstring w(p); std::replace(w.begin(), w.end(), L'/', L'\\'); return w; }

// The names below are replaced in the whole program, so the real ones have to be fetched by hand.
template <class F> static F real(const char* name, F) { return (F)GetProcAddress(GetModuleHandleW(L"kernelbase.dll"), name); }
#define REAL(name) ([] { static const auto f = real(#name, (decltype(&name))nullptr); return f; }())
static double now() { static LARGE_INTEGER f, z; LARGE_INTEGER t; if (!f.QuadPart) { QueryPerformanceFrequency(&f); QueryPerformanceCounter(&z); } QueryPerformanceCounter(&t); return double(t.QuadPart - z.QuadPart) / f.QuadPart; }
static bool g_timing;   // tests: says which calls take long
struct Slow { const char* w; std::wstring n; double t = now(); Slow(const char* w, const wchar_t* n) : w(w) { if (g_timing && n) this->n = n; } ~Slow() { if (!g_timing) return; const DWORD e = GetLastError(); const double d = now() - t; if (d > .03) fprintf(stderr, "[SLOW] %7.2f s: %s %ls took %.0f ms\n", t, w, n.c_str(), d * 1000); SetLastError(e); } };
static std::wstring g_local, g_hdd;   // the app's own folder, and where the console's hard disk is kept
static BOOL WINAPI x_CloseHandle(HANDLE h) { return vfs::close(h) ? TRUE : REAL(CloseHandle)(h); }
// The title's own folders of the hard disk lie beside the game: on the app's storage instead
static std::wstring place(const wchar_t* p) {
	if (!p) return L"";
	if (!vfs::disc.empty()) { const std::wstring w = vfs::low(p); for (auto n : { L"\\udata", L"\\tdata" }) if (vfs::under(w, vfs::disc + n)) return g_hdd + L"\\hdd" + w.substr(vfs::disc.size()); }
	return p;
}
static bool inside(const std::wstring& p) { return !vfs::disc.empty() && vfs::mine(vfs::low(p.c_str())); }
static std::mutex g_pathLock; static std::map<HANDLE, std::wstring> g_paths;   // the path behind each open file: this system does not tell
static HANDLE WINAPI x_CreateFileW(LPCWSTR p0, DWORD a, DWORD s, LPSECURITY_ATTRIBUTES sa, DWORD d, DWORD f, HANDLE t) {
	const std::wstring at = place(p0); const wchar_t* p = at.c_str(); Slow slow("open", p);
	if (inside(at)) return vfs::create(p, a, d, f);
	HANDLE h = usb(p) ? CreateFileFromAppW(back(p).c_str(), a, s, sa, d, f, t) : REAL(CreateFileW)(p, a, s, sa, d, f, t);
	if (h != INVALID_HANDLE_VALUE) { const DWORD e = GetLastError(); std::lock_guard<std::mutex> l(g_pathLock); g_paths[h] = back(p0); SetLastError(e); }
	return h;
}
static DWORD WINAPI x_GetFinalPathNameByHandleW(HANDLE h, LPWSTR o, DWORD n, DWORD f) {
	const bool v = vfs::has(h); const DWORD r = v ? 0 : REAL(GetFinalPathNameByHandleW)(h, o, n, f); if (r) return r;
	static int said; if (!v && !said++) fprintf(stderr, "[XBOX] path of a handle: error %lu, own list used\n", GetLastError());
	std::wstring w; if (v) w = back(vfs::path(h).c_str()); else { std::lock_guard<std::mutex> l(g_pathLock); auto i = g_paths.find(h); if (i == g_paths.end()) { SetLastError(ERROR_PATH_NOT_FOUND); return 0; } w = i->second; }
	 if (w.compare(0, 4, L"\\\\?\\")) w = L"\\\\?\\" + w; while (w.size() > 7 && w.back() == L'\\') w.pop_back();
	if (w.size() >= n) return (DWORD)w.size() + 1; wcscpy_s(o, n, w.c_str()); return (DWORD)w.size();
}
static BOOL WINAPI x_GetDiskFreeSpaceExW(LPCWSTR p, PULARGE_INTEGER a, PULARGE_INTEGER b, PULARGE_INTEGER c) { return REAL(GetDiskFreeSpaceExW)(p ? p : g_local.c_str(), a, b, c); }
static HANDLE WINAPI x_CreateFileA(LPCSTR p, DWORD a, DWORD s, LPSECURITY_ATTRIBUTES sa, DWORD d, DWORD f, HANDLE t) { return x_CreateFileW(wide(p).c_str(), a, s, sa, d, f, t); }
static BOOL WINAPI x_GetFileAttributesExW(LPCWSTR p0, GET_FILEEX_INFO_LEVELS l, LPVOID o) { const std::wstring at = place(p0); const wchar_t* p = at.c_str(); Slow slow("attributes", p); if (inside(at)) return vfs::info(p, (WIN32_FILE_ATTRIBUTE_DATA*)o); return usb(p) ? GetFileAttributesExFromAppW(back(p).c_str(), l, o) : REAL(GetFileAttributesExW)(p, l, o); }
static DWORD WINAPI x_GetFileAttributesW(LPCWSTR p) { WIN32_FILE_ATTRIBUTE_DATA d; return x_GetFileAttributesExW(p, GetFileExInfoStandard, &d) ? d.dwFileAttributes : INVALID_FILE_ATTRIBUTES; }
static DWORD WINAPI x_GetFileAttributesA(LPCSTR p) { return x_GetFileAttributesW(wide(p).c_str()); }
static HANDLE WINAPI x_FindFirstFileW(LPCWSTR p0, LPWIN32_FIND_DATAW d) { const std::wstring at = place(p0); const wchar_t* p = at.c_str(); Slow slow("search", p); if (inside(at)) return vfs::findFirst(p, d); return usb(p) ? FindFirstFileExFromAppW(back(p).c_str(), FindExInfoStandard, d, FindExSearchNameMatch, nullptr, 0) : FindFirstFileExW(p, FindExInfoStandard, d, FindExSearchNameMatch, nullptr, 0); }
static BOOL WINAPI x_CreateDirectoryW(LPCWSTR p0, LPSECURITY_ATTRIBUTES s) { const std::wstring at = place(p0); const wchar_t* p = at.c_str(); Slow slow("new folder", p); if (inside(at)) return vfs::mkdir(p); return usb(p) ? CreateDirectoryFromAppW(back(p).c_str(), s) : REAL(CreateDirectoryW)(p, s); }
static BOOL WINAPI x_CreateDirectoryA(LPCSTR p, LPSECURITY_ATTRIBUTES s) { return x_CreateDirectoryW(wide(p).c_str(), s); }
static FILE* __cdecl x_fopen(const char* p, const char* m) {
	const std::wstring w = back(wide(p).c_str());
	if (!inside(w) && !usb(w.c_str())) { const std::wstring wm = wide(m); return _wfopen(wide(p).c_str(), wm.c_str()); }
	if (inside(w)) {   // the C library wants a real file: a copy for as long as it is open (only small files are read this way)
		HANDLE k = x_CreateFileW(w.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr); if (k == INVALID_HANDLE_VALUE) { errno = ENOENT; return nullptr; }
		static std::atomic<int> count; FILE* c = _wfopen((g_local + L"\\copy" + std::to_wstring(count++) + L".tmp").c_str(), L"w+bD"); std::vector<char> b(1 << 20); DWORD g;
		while (c && vfs::transfer(k, b.data(), (DWORD)b.size(), &g, nullptr, false) && g) fwrite(b.data(), 1, g, c); if (c) rewind(c); vfs::close(k); return c; }
	const bool write = strpbrk(m, "wa+") != nullptr;
	HANDLE h = CreateFileFromAppW(w.c_str(), write ? GENERIC_READ | GENERIC_WRITE : GENERIC_READ, FILE_SHARE_READ, nullptr, *m == 'w' ? CREATE_ALWAYS : *m == 'a' ? OPEN_ALWAYS : OPEN_EXISTING, 0, nullptr);
	if (h == INVALID_HANDLE_VALUE) { errno = ENOENT; return nullptr; }
	const int fd = _open_osfhandle((intptr_t)h, write ? _O_RDWR | _O_BINARY : _O_RDONLY | _O_BINARY);
	FILE* f = fd < 0 ? nullptr : _fdopen(fd, m); if (f && *m == 'a') fseek(f, 0, SEEK_END); return f;
}
static int WINAPI x_SHCreateDirectoryExW(HWND, LPCWSTR p, const SECURITY_ATTRIBUTES*) { std::error_code e; fs::create_directories(p, e); return e ? ERROR_PATH_NOT_FOUND : ERROR_SUCCESS; }

static BOOL WINAPI x_ReadFile(HANDLE h, LPVOID b, DWORD n, LPDWORD g, LPOVERLAPPED o) { Slow slow("read", L"-"); return vfs::has(h) ? vfs::transfer(h, b, n, g, o, false) : REAL(ReadFile)(h, b, n, g, o); }
static BOOL WINAPI x_WriteFile(HANDLE h, LPCVOID b, DWORD n, LPDWORD g, LPOVERLAPPED o) { Slow slow("write", L"-"); return vfs::has(h) ? vfs::transfer(h, (void*)b, n, g, o, true) : REAL(WriteFile)(h, b, n, g, o); }
static BOOL WINAPI x_FlushFileBuffers(HANDLE h) { Slow slow("flush", L"-"); return vfs::has(h) ? TRUE : REAL(FlushFileBuffers)(h); }
static BOOL WINAPI x_SetFilePointerEx(HANDLE h, LARGE_INTEGER d, PLARGE_INTEGER o, DWORD m) { return vfs::has(h) ? vfs::seek(h, d, o, m) : REAL(SetFilePointerEx)(h, d, o, m); }
static DWORD WINAPI x_SetFilePointer(HANDLE h, LONG d, PLONG hi, DWORD m) { if (!vfs::has(h)) return REAL(SetFilePointer)(h, d, hi, m); LARGE_INTEGER a, o; a.QuadPart = hi ? (LONGLONG)*hi << 32 | (DWORD)d : d; if (!vfs::seek(h, a, &o, m)) return INVALID_SET_FILE_POINTER; if (hi) *hi = o.HighPart; SetLastError(0); return o.LowPart; }
static BOOL WINAPI x_GetFileSizeEx(HANDLE h, PLARGE_INTEGER o) { if (!vfs::has(h)) return REAL(GetFileSizeEx)(h, o); o->QuadPart = vfs::size(h); return TRUE; }
static BOOL WINAPI x_SetEndOfFile(HANDLE h) { return vfs::has(h) ? vfs::resize(h, -1) : REAL(SetEndOfFile)(h); }
static BOOL WINAPI x_SetFileInformationByHandle(HANDLE h, FILE_INFO_BY_HANDLE_CLASS c, LPVOID p, DWORD n) { return vfs::has(h) ? vfs::setInfo(h, c, p) : REAL(SetFileInformationByHandle)(h, c, p, n); }
static BOOL WINAPI x_GetFileInformationByHandle(HANDLE h, LPBY_HANDLE_FILE_INFORMATION d) { return vfs::has(h) ? vfs::infoByHandle(h, d) : REAL(GetFileInformationByHandle)(h, d); }
static BOOL WINAPI x_SetFileTime(HANDLE h, const FILETIME* a, const FILETIME* b, const FILETIME* c) { return vfs::has(h) ? TRUE : REAL(SetFileTime)(h, a, b, c); }
static DWORD WINAPI x_GetFileType(HANDLE h) { return vfs::has(h) ? FILE_TYPE_DISK : REAL(GetFileType)(h); }
static BOOL WINAPI x_DuplicateHandle(HANDLE a, HANDLE h, HANDLE b, LPHANDLE o, DWORD c, BOOL i, DWORD f) { if (!vfs::has(h)) return REAL(DuplicateHandle)(a, h, b, o, c, i, f); *o = vfs::again(h); if (f & DUPLICATE_CLOSE_SOURCE) vfs::close(h); return TRUE; }
static BOOL WINAPI x_FindNextFileW(HANDLE h, LPWIN32_FIND_DATAW d) { const int r = vfs::findNext(h, d); return r < 0 ? REAL(FindNextFileW)(h, d) : r; }
static BOOL WINAPI x_FindClose(HANDLE h) { return vfs::findClose(h) ? TRUE : REAL(FindClose)(h); }
static BOOL WINAPI x_DeleteFileW(LPCWSTR p0) { const std::wstring p = place(p0); return inside(p) ? vfs::remove(p.c_str(), false) : usb(p.c_str()) ? DeleteFileFromAppW(back(p.c_str()).c_str()) : REAL(DeleteFileW)(p.c_str()); }
static BOOL WINAPI x_RemoveDirectoryW(LPCWSTR p0) { const std::wstring p = place(p0); return inside(p) ? vfs::remove(p.c_str(), true) : usb(p.c_str()) ? RemoveDirectoryFromAppW(back(p.c_str()).c_str()) : REAL(RemoveDirectoryW)(p.c_str()); }
static BOOL WINAPI x_MoveFileExW(LPCWSTR a0, LPCWSTR b0, DWORD f) { const std::wstring a = place(a0), b = place(b0); return inside(a) ? vfs::move(a.c_str(), b.c_str(), (f & MOVEFILE_REPLACE_EXISTING) != 0) : REAL(MoveFileExW)(a.c_str(), b.c_str(), f); }
static HMODULE LoadPackagedLibraryOrSystem() { HMODULE m = GetModuleHandleW(L"d3dcompiler_47.dll"); return m ? m : LoadLibraryExW(L"d3dcompiler_47.dll", nullptr, 0); }
static HRESULT WINAPI x_D3DCompile(LPCVOID s, SIZE_T n, LPCSTR name, const D3D_SHADER_MACRO* m, ID3DInclude* i, LPCSTR e, LPCSTR t, UINT a, UINT b, ID3DBlob** c, ID3DBlob** x) {
	static const auto f = (decltype(&D3DCompile))GetProcAddress(LoadPackagedLibraryOrSystem(), "D3DCompile"); Slow slow("shader compile", nullptr); return f(s, n, name, m, i, e, t, a, b, c, x);
}

// ---------------------------------------------------------------- memory
static DWORD page(DWORD p) { return p == PAGE_EXECUTE_READWRITE ? PAGE_READWRITE : p == PAGE_EXECUTE_READ ? PAGE_READONLY : p; }
static HANDLE WINAPI x_CreateFileMappingW(HANDLE f, LPSECURITY_ATTRIBUTES s, DWORD p, DWORD hi, DWORD lo, LPCWSTR n) { return CreateFileMappingFromApp(f, s, p, (ULONG64)hi << 32 | lo, n); }
static HANDLE WINAPI x_CreateFileMappingA(HANDLE f, LPSECURITY_ATTRIBUTES s, DWORD p, DWORD hi, DWORD lo, LPCSTR) { return x_CreateFileMappingW(f, s, p, hi, lo, nullptr); }
static LPVOID WINAPI x_MapViewOfFileEx(HANDLE m, DWORD access, DWORD hi, DWORD lo, SIZE_T n, LPVOID at) {
	void* p = REAL(MapViewOfFileEx)(m, access, hi, lo, n, at);   // the ...3FromApp one refuses every fixed address (error 87)
	if (!p) { const DWORD e = GetLastError(); fprintf(stderr, "[XBOX] map %zu KB at %p: error %lu\n", n >> 10, at, e); SetLastError(e); }
	return p;
}
static LPVOID WINAPI x_VirtualAlloc(LPVOID a, SIZE_T n, DWORD t, DWORD p) {
	void* r = VirtualAllocFromApp(a, n, t, page(p));
	if (!r) { const DWORD e = GetLastError(); fprintf(stderr, "[XBOX] alloc %zu KB at %p type %lx protect %lx: error %lu\n", n >> 10, a, t, p, e); SetLastError(e); }
	return r;
}
static BOOL WINAPI x_VirtualProtect(LPVOID a, SIZE_T n, DWORD p, PDWORD o) { ULONG old = 0; const BOOL r = VirtualProtectFromApp(a, n, page(p), &old); if (o) *o = old; return r; }

// ---------------------------------------------------------------- window: one, the size of the screen
static UINT g_w = 1920, g_h = 1080;
static HANDLE g_never;
static HWND WINAPI x_CreateWindowExA(DWORD, LPCSTR, LPCSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, LPVOID) { return kWindow; }
static LRESULT WINAPI x_DefWindowProcA(HWND, UINT, WPARAM, LPARAM) { return 0; }
static BOOL WINAPI x_GetClientRect(HWND, LPRECT r) { *r = { 0, 0, (LONG)g_w, (LONG)g_h }; return TRUE; }
static BOOL WINAPI x_GetMessageA(LPMSG, HWND, UINT, UINT) { for (;;) WaitForSingleObject(g_never, INFINITE); }
static HWND WINAPI x_GetForegroundWindow() { return kWindow; }
static ATOM WINAPI x_RegisterClassA(const WNDCLASSA*) { return 1; }
static BOOL WINAPI x_SystemParametersInfoA(UINT a, UINT, PVOID o, UINT) { if (a != SPI_GETWORKAREA) return FALSE; *(RECT*)o = { 0, 0, (LONG)g_w, (LONG)g_h }; return TRUE; }
static int WINAPI x_MessageBoxA(HWND, LPCSTR t, LPCSTR c, UINT) { fprintf(stderr, "MESSAGE %s: %s\n", c, t); fflush(stderr); return 1; }
static BOOL WINAPI x_PulseEvent(HANDLE h) { SetEvent(h); return ResetEvent(h); }
static HRESULT WINAPI x_CreateDXGIFactory(REFIID i, void** o) { return CreateDXGIFactory1(i, o); }

static void bufferTest(ID3D11Device* d, ID3D11DeviceContext* c) {   // which way of handing small data to the graphics chip is quick
	D3D11_FEATURE_DATA_D3D11_OPTIONS o = { }; HRESULT hr = d->CheckFeatureSupport(D3D11_FEATURE_D3D11_OPTIONS, &o, sizeof o);
	D3D11_FEATURE_DATA_THREADING th = { }; d->CheckFeatureSupport(D3D11_FEATURE_THREADING, &th, sizeof th);
	fprintf(stderr, "[BUF] options %lx: offsets %d, partial update %d, no-overwrite constants %d, clear view %d; threads create %d lists %d\n", hr, o.ConstantBufferOffsetting, o.ConstantBufferPartialUpdate, o.MapNoOverwriteOnDynamicConstantBuffer, o.ClearView, th.DriverConcurrentCreates, th.DriverCommandLists);
	static char data[65536]; winrt::com_ptr<ID3D11DeviceContext1> c1; c->QueryInterface(IID_PPV_ARGS(c1.put()));
	for (UINT size : { 256u, 1024u, 3072u, 4096u }) for (int kind = 0; kind < 4; kind++) {
		D3D11_BUFFER_DESC b = { size, D3D11_USAGE_DYNAMIC, D3D11_BIND_CONSTANT_BUFFER, D3D11_CPU_ACCESS_WRITE, 0, 0 }; winrt::com_ptr<ID3D11Buffer> buf;
		if (kind == 1) { b.Usage = D3D11_USAGE_DEFAULT; b.CPUAccessFlags = 0; }
		if (kind == 2) { b.ByteWidth = 4 << 20; b.BindFlags = D3D11_BIND_VERTEX_BUFFER; }
		if (kind == 3) { b.ByteWidth = 4 << 20; if (!o.ConstantBufferOffsetting) continue; }
		if (FAILED(hr = d->CreateBuffer(&b, nullptr, buf.put()))) { fprintf(stderr, "[BUF] kind %d: %lx\n", kind, hr); continue; }
		const int n = 2000; const double t = now(); ID3D11Buffer* p = buf.get();
		for (int i = 0; i < n; i++) {
			if (kind == 1) c->UpdateSubresource(p, 0, nullptr, data, 0, 0);
			else { D3D11_MAPPED_SUBRESOURCE m; const UINT at = kind ? i % 1000 * 4096 : 0; if (FAILED(c->Map(p, 0, at || kind && i ? D3D11_MAP_WRITE_NO_OVERWRITE : D3D11_MAP_WRITE_DISCARD, 0, &m))) { fprintf(stderr, "[BUF] map failed\n"); break; } memcpy((char*)m.pData + at, data, size); c->Unmap(p, 0); }
			if (kind == 3) { UINT first = i % 1000 * 256, count = (size + 255) / 256 * 16; c1->VSSetConstantBuffers1(5, 1, &p, &first, &count); } else if (kind != 2) c->VSSetConstantBuffers(5, 1, &p);
		}
		const char* k[] = { "map discard", "update", "vertex ring no-overwrite", "constant ring with offset" };
		fprintf(stderr, "[BUF] %u bytes, %s: %.1f us each\n", size, k[kind], (now() - t) / n * 1e6);
	}
	c->Flush();
}
static HRESULT WINAPI x_D3D11CreateDeviceAndSwapChain(IDXGIAdapter*, D3D_DRIVER_TYPE, HMODULE, UINT flags, const D3D_FEATURE_LEVEL* lv, UINT nlv, UINT sdk,
		const DXGI_SWAP_CHAIN_DESC* sd, IDXGISwapChain** swap, ID3D11Device** dev, D3D_FEATURE_LEVEL* got, ID3D11DeviceContext** ctx) {
	*swap = nullptr; *dev = nullptr; *ctx = nullptr;
	HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, lv, nlv, sdk, dev, got, ctx);
	if (FAILED(hr)) { fprintf(stderr, "[XBOX] device: %08lx\n", hr); return hr; }
	winrt::com_ptr<ID3D11Device> d; d.copy_from(*dev);
	winrt::com_ptr<IDXGIAdapter> ad; winrt::com_ptr<IDXGIFactory2> f;
	auto dx = d.as<IDXGIDevice1>(); dx->SetMaximumFrameLatency(1); dx->GetAdapter(ad.put()); ad->GetParent(IID_PPV_ARGS(f.put()));
	DXGI_SWAP_CHAIN_DESC1 s = { sd->BufferDesc.Width, sd->BufferDesc.Height, DXGI_FORMAT_R8G8B8A8_UNORM, FALSE, { 1, 0 }, DXGI_USAGE_RENDER_TARGET_OUTPUT | DXGI_USAGE_SHADER_INPUT, 2, DXGI_SCALING_STRETCH, DXGI_SWAP_EFFECT_FLIP_DISCARD, DXGI_ALPHA_MODE_UNSPECIFIED, 0 };
	winrt::com_ptr<IDXGISwapChain1> sc;
	hr = sd->Flags ? DXGI_ERROR_UNSUPPORTED : f->CreateSwapChainForCoreWindow(*dev, winrt::get_unknown(g_window.get()), &s, nullptr, sc.put());   // first try wants tearing: not here
	if (FAILED(hr)) { if (!sd->Flags) fprintf(stderr, "[XBOX] swap chain %ux%u: %08lx\n", s.Width, s.Height, hr); (*ctx)->Release(); (*dev)->Release(); *dev = nullptr; *ctx = nullptr; return hr; }
	fprintf(stderr, "[XBOX] picture %ux%u, level %x\n", s.Width, s.Height, got ? *got : 0);
	if (getenv("XBOX_BUFTEST")) bufferTest(*dev, *ctx);
	*swap = sc.as<IDXGISwapChain>().detach(); return S_OK;
}

// ---------------------------------------------------------------- controller
static std::mutex g_padLock; static GamepadReading g_read[4] = { }; static bool g_there[4] = { }; static GamepadVibration g_shake[4] = { };
static void pads() {   // on a thread of its own: asking takes a while on this console
	winrt::init_apartment(); GamepadVibration sent[4] = { };
	for (;; Sleep(4)) {
		try {
			auto all = Gamepad::Gamepads(); const uint32_t n = std::min(4u, all.Size());
			for (uint32_t i = 0; i < 4; i++) {
				GamepadReading r = { }; if (i < n) r = all.GetAt(i).GetCurrentReading();
				GamepadVibration v; { std::lock_guard<std::mutex> l(g_padLock); g_there[i] = i < n; g_read[i] = r; v = g_visible ? g_shake[i] : GamepadVibration{ }; }
				if (i < n && !(v == sent[i])) { all.GetAt(i).Vibration(v); sent[i] = v; }
			}
		} catch (winrt::hresult_error const&) { }
	}
}
static DWORD WINAPI x_XInputGetState(DWORD i, XINPUT_STATE* s) {
	if (i > 3) return ERROR_DEVICE_NOT_CONNECTED;
	GamepadReading r; { std::lock_guard<std::mutex> l(g_padLock); if (!g_there[i]) return ERROR_DEVICE_NOT_CONNECTED; r = g_read[i]; }
	static DWORD count; s->dwPacketNumber = ++count; const auto b = uint32_t(r.Buttons); auto has = [b](GamepadButtons x) { return (b & uint32_t(x)) != 0; };
	WORD w = 0;
	if (has(GamepadButtons::DPadUp)) w |= XINPUT_GAMEPAD_DPAD_UP; if (has(GamepadButtons::DPadDown)) w |= XINPUT_GAMEPAD_DPAD_DOWN;
	if (has(GamepadButtons::DPadLeft)) w |= XINPUT_GAMEPAD_DPAD_LEFT; if (has(GamepadButtons::DPadRight)) w |= XINPUT_GAMEPAD_DPAD_RIGHT;
	if (has(GamepadButtons::Menu)) w |= XINPUT_GAMEPAD_START; if (has(GamepadButtons::View)) w |= XINPUT_GAMEPAD_BACK;
	if (has(GamepadButtons::LeftThumbstick)) w |= XINPUT_GAMEPAD_LEFT_THUMB; if (has(GamepadButtons::RightThumbstick)) w |= XINPUT_GAMEPAD_RIGHT_THUMB;
	if (has(GamepadButtons::LeftShoulder)) w |= XINPUT_GAMEPAD_LEFT_SHOULDER; if (has(GamepadButtons::RightShoulder)) w |= XINPUT_GAMEPAD_RIGHT_SHOULDER;
	if (has(GamepadButtons::A)) w |= XINPUT_GAMEPAD_A; if (has(GamepadButtons::B)) w |= XINPUT_GAMEPAD_B; if (has(GamepadButtons::X)) w |= XINPUT_GAMEPAD_X; if (has(GamepadButtons::Y)) w |= XINPUT_GAMEPAD_Y;
	auto axis = [](double v) { return SHORT(std::clamp(v, -1., 1.) * 32767); };
	s->Gamepad = { w, BYTE(r.LeftTrigger * 255), BYTE(r.RightTrigger * 255), axis(r.LeftThumbstickX), axis(r.LeftThumbstickY), axis(r.RightThumbstickX), axis(r.RightThumbstickY) };
	return ERROR_SUCCESS;
}
static DWORD WINAPI x_XInputSetState(DWORD i, XINPUT_VIBRATION* v) {
	if (i > 3) return ERROR_DEVICE_NOT_CONNECTED;
	std::lock_guard<std::mutex> l(g_padLock); g_shake[i].LeftMotor = v->wLeftMotorSpeed / 65535.; g_shake[i].RightMotor = v->wRightMotorSpeed / 65535.; return g_there[i] ? ERROR_SUCCESS : ERROR_DEVICE_NOT_CONNECTED;
}

// ---------------------------------------------------------------- timers, on the newer calls every app has
struct Timer { PTP_TIMER t; WAITORTIMERCALLBACK f; void* a; };
static void CALLBACK tick(PTP_CALLBACK_INSTANCE, void* p, PTP_TIMER) { auto t = (Timer*)p; t->f(t->a, TRUE); }
static HANDLE WINAPI x_CreateTimerQueue() { return (HANDLE)1; }
static BOOL WINAPI x_CreateTimerQueueTimer(PHANDLE out, HANDLE, WAITORTIMERCALLBACK f, PVOID a, DWORD due, DWORD period, ULONG) {
	auto t = new Timer{ nullptr, f, a }; t->t = CreateThreadpoolTimer(tick, t, nullptr); if (!t->t) { delete t; return FALSE; }
	*out = t; LARGE_INTEGER d; d.QuadPart = -10000ll * due; FILETIME ft = { d.LowPart, (DWORD)d.HighPart }; SetThreadpoolTimer(t->t, &ft, period, 0); return TRUE;
}
static BOOL WINAPI x_DeleteTimerQueueTimer(HANDLE, HANDLE h, HANDLE done) { auto t = (Timer*)h; SetThreadpoolTimer(t->t, nullptr, 0, 0); if (done) { WaitForThreadpoolTimerCallbacks(t->t, TRUE); CloseThreadpoolTimer(t->t); delete t; if (done != INVALID_HANDLE_VALUE) SetEvent(done); } return TRUE; }
static HANDLE WINAPI x_CreateToolhelp32Snapshot(DWORD, DWORD) { return INVALID_HANDLE_VALUE; }
static ULONG WINAPI x_GetAdaptersAddresses(ULONG, ULONG, PVOID, PVOID, PULONG) { return ERROR_NO_DATA; }

// ---------------------------------------------------------------- the calls above in place of the PC's
extern "C" {
const IN6_ADDR in6addr_any = { };
static long long no() { return 0; }
#define PUT(name) void* __imp_##name = (void*)&x_##name;
#define NONE(name) void* __imp_##name = (void*)&no;
PUT(fopen) PUT(CloseHandle) PUT(ReadFile) PUT(WriteFile) PUT(FlushFileBuffers) PUT(SetFilePointerEx) PUT(SetFilePointer) PUT(GetFileSizeEx) PUT(SetEndOfFile) PUT(SetFileInformationByHandle) PUT(GetFileInformationByHandle) PUT(SetFileTime) PUT(GetFileType) PUT(DuplicateHandle) PUT(FindNextFileW) PUT(FindClose) PUT(DeleteFileW) PUT(RemoveDirectoryW) PUT(MoveFileExW) PUT(D3DCompile) PUT(GetFinalPathNameByHandleW) PUT(GetDiskFreeSpaceExW) PUT(CreateFileW) PUT(CreateFileA) PUT(GetFileAttributesExW) PUT(GetFileAttributesW) PUT(GetFileAttributesA) PUT(FindFirstFileW) PUT(CreateDirectoryW) PUT(CreateDirectoryA) PUT(SHCreateDirectoryExW)
PUT(CreateFileMappingW) PUT(CreateFileMappingA) PUT(MapViewOfFileEx) PUT(VirtualAlloc) PUT(VirtualProtect)
PUT(CreateWindowExA) PUT(DefWindowProcA) PUT(GetClientRect) PUT(GetMessageA) PUT(GetForegroundWindow) PUT(RegisterClassA) PUT(SystemParametersInfoA) PUT(MessageBoxA) PUT(PulseEvent)
PUT(XInputGetState) PUT(XInputSetState) PUT(CreateTimerQueue) PUT(CreateTimerQueueTimer) PUT(DeleteTimerQueueTimer) PUT(CreateToolhelp32Snapshot) PUT(GetAdaptersAddresses)
NONE(Thread32First) NONE(Thread32Next) NONE(AttachConsole) NONE(K32GetModuleInformation) NONE(timeBeginPeriod) NONE(timeEndPeriod)
NONE(AdjustWindowRect) NONE(ClientToScreen) NONE(ClipCursor) NONE(CreateCompatibleDC) NONE(CreateDIBSection) NONE(CreateFontW) NONE(DeleteDC) NONE(DeleteObject) NONE(DestroyWindow) NONE(DispatchMessageA)
NONE(EnumDisplaySettingsA) NONE(ExtTextOutW) NONE(GdiFlush) NONE(GetAsyncKeyState) NONE(GetBestInterface) NONE(GetDC) NONE(GetMonitorInfoA) NONE(GetRawInputData) NONE(GetTextExtentPoint32W) NONE(GetWindowPlacement)
NONE(LoadCursorA) NONE(LoadIconA) NONE(MonitorFromWindow) NONE(PeekMessageA) NONE(PostMessageA) NONE(PostQuitMessage) NONE(RegisterRawInputDevices) NONE(ReleaseCapture) NONE(ReleaseDC) NONE(SelectObject) NONE(SetBkColor)
NONE(SetBkMode) NONE(SetCapture) NONE(SetCursor) NONE(SetTextColor) NONE(SetWindowLongA) NONE(SetWindowPlacement) NONE(SetWindowPos) NONE(SetWindowTextW) NONE(ShowWindow) NONE(StretchDIBits) NONE(SymFromAddr)
NONE(SymGetOptions) NONE(SymInitialize) NONE(SymSetOptions) NONE(TranslateMessage) NONE(waveOutClose) NONE(waveOutPrepareHeader) NONE(waveOutReset) NONE(waveOutUnprepareHeader) NONE(waveOutWrite)
static unsigned x_waveOutOpen() { return 2; }   // no such device
PUT(waveOutOpen)
BOOL WINAPI CloseHandle(HANDLE h) { return x_CloseHandle(h); }
HRESULT WINAPI D3DCompile(LPCVOID s, SIZE_T n, LPCSTR name, const D3D_SHADER_MACRO* m, ID3DInclude* i, LPCSTR e, LPCSTR t, UINT a, UINT b, ID3DBlob** c, ID3DBlob** x) { return x_D3DCompile(s, n, name, m, i, e, t, a, b, c, x); }
DWORD WINAPI XInputGetState(DWORD i, XINPUT_STATE* s) noexcept { return x_XInputGetState(i, s); }
DWORD WINAPI XInputSetState(DWORD i, XINPUT_VIBRATION* v) noexcept { return x_XInputSetState(i, v); }
HRESULT WINAPI CreateDXGIFactory(REFIID i, void** o) { return x_CreateDXGIFactory(i, o); }
HRESULT WINAPI D3D11CreateDeviceAndSwapChain(IDXGIAdapter* a, D3D_DRIVER_TYPE t, HMODULE m, UINT f, const D3D_FEATURE_LEVEL* l, UINT n, UINT s, const DXGI_SWAP_CHAIN_DESC* d, IDXGISwapChain** w, ID3D11Device** v, D3D_FEATURE_LEVEL* g, ID3D11DeviceContext** c) { return x_D3D11CreateDeviceAndSwapChain(a, t, m, f, l, n, s, d, w, v, g, c); }
long long K32GetModuleInformation() { return 0; }
long long CreateToolhelp32Snapshot() { return -1; }
long long Thread32First() { return 0; }
long long Thread32Next() { return 0; }
long long GetAdaptersAddresses() { return ERROR_NO_DATA; }
MMRESULT WINAPI timeBeginPeriod(UINT) { return 0; }
MMRESULT WINAPI timeEndPeriod(UINT) { return 0; }
BOOL WINAPI AttachConsole(DWORD) { return FALSE; }
BOOL WINAPI K32EnumProcessModules(HANDLE, HMODULE*, DWORD, LPDWORD n) { if (n) *n = 0; return FALSE; }
// SDL is only linked for its controller part, which the calls above replace
#define SDL(name) long long name() { return 0; }
SDL(SDL_AddEventWatch) SDL(SDL_CloseGamepad) SDL(SDL_CreateMutex) SDL(SDL_GamepadConnected) SDL(SDL_GetGamepadAxis) SDL(SDL_GetGamepadButton) SDL(SDL_GetGamepadName) SDL(SDL_GetGamepads) SDL(SDL_GetVersion) SDL(SDL_InitSubSystem) SDL(SDL_LockMutex)
SDL(SDL_LockSpinlock) SDL(SDL_OpenGamepad) SDL(SDL_RumbleGamepad) SDL(SDL_SetEventEnabled) SDL(SDL_SetHint) SDL(SDL_UnlockMutex) SDL(SDL_UnlockSpinlock) SDL(SDL_UpdateGamepads) SDL(SDL_free)
const char* SDL_GetError() { return "not in the Xbox app"; }
unsigned long long SDL_GetTicks() { return GetTickCount64(); }
int SDL_strcasecmp(const char* a, const char* b) { return _stricmp(a, b); }
}

// ---------------------------------------------------------------- the app
static LONG CALLBACK onCrash(EXCEPTION_POINTERS* info) {   // last in line: only what the game's own handler did not serve
	const DWORD code = info->ExceptionRecord->ExceptionCode;
	if (code != EXCEPTION_ACCESS_VIOLATION && code != EXCEPTION_STACK_OVERFLOW && code != EXCEPTION_ILLEGAL_INSTRUCTION && code != EXCEPTION_PRIV_INSTRUCTION && code != 0xC0000409) return EXCEPTION_CONTINUE_SEARCH;
	const DWORD64 base = (DWORD64)GetModuleHandleW(nullptr); CONTEXT c = *info->ContextRecord;
	fprintf(stderr, "CRASH %08lx at app+%llx, address %llx\n", code, c.Rip - base, info->ExceptionRecord->NumberParameters > 1 ? info->ExceptionRecord->ExceptionInformation[1] : 0);
	if (code != EXCEPTION_STACK_OVERFLOW) for (int i = 0; i < 24 && c.Rip; i++) {
		DWORD64 image = 0, frame = 0; void* data = nullptr; auto f = RtlLookupFunctionEntry(c.Rip, &image, nullptr);
		fprintf(stderr, "  %s+%llx\n", image == base ? "app" : "system", c.Rip - (image ? image : base)); if (!f) break;
		RtlVirtualUnwind(UNW_FLAG_NHANDLER, image, c.Rip, f, &c, &data, &frame, nullptr);
	}
	fflush(stderr); return EXCEPTION_CONTINUE_SEARCH;
}
// Apps are ended for using a handle that is not valid; on a PC the call just fails. The game does it, so here too the call just fails.
static LONG CALLBACK onHandle(EXCEPTION_POINTERS* info) {
	const DWORD k = info->ExceptionRecord->ExceptionCode; if (k == 0x40010006 || k == 0x4001000A) return EXCEPTION_CONTINUE_EXECUTION;   // text for a debugger
	if (k != 0xC0000008) return EXCEPTION_CONTINUE_SEARCH;
	static std::atomic<int> n; if (n++ < 6) { const DWORD64 base = (DWORD64)GetModuleHandleW(nullptr); CONTEXT c = *info->ContextRecord; fprintf(stderr, "[XBOX] a handle that is not valid:");
		for (int i = 0; i < 12 && c.Rip; i++) { DWORD64 image = 0, frame = 0; void* data = nullptr; auto f = RtlLookupFunctionEntry(c.Rip, &image, nullptr); if (image == base) fprintf(stderr, " app+%llx", c.Rip - image); if (!f) break; RtlVirtualUnwind(UNW_FLAG_NHANDLER, image, c.Rip, f, &c, &data, &frame, nullptr); }
		fprintf(stderr, "\n"); }
	return EXCEPTION_CONTINUE_EXECUTION;
}
static void set(const std::string& n, const std::string& v) { _putenv_s(n.c_str(), v.c_str()); SetEnvironmentVariableA(n.c_str(), v.c_str()); }

// Tests (XBOX_SAMPLE=<start> <seconds>): where each thread is, 500 times a second; names are looked up on the PC (samples.py)
static void sampler(double from, double secs) {
	auto next = (LONG(NTAPI*)(HANDLE, HANDLE, ACCESS_MASK, ULONG, ULONG, PHANDLE))GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtGetNextThread");
	auto suspend = (DWORD(WINAPI*)(HANDLE))GetProcAddress(GetModuleHandleW(L"kernelbase.dll"), "SuspendThread"); auto context = (BOOL(WINAPI*)(HANDLE, LPCONTEXT))GetProcAddress(GetModuleHandleW(L"kernelbase.dll"), "GetThreadContext");
	if (!next || !suspend || !context) { fprintf(stderr, "[XBOX] no sampling here\n"); return; }
	while (now() < from) Sleep(50);
	struct T { HANDLE h; DWORD id; uint64_t cpu; std::map<uint64_t, int> at, in; int n; }; std::vector<T> all; HANDLE h = nullptr;
	auto cpu = [](HANDLE t) { FILETIME c, e, k, u; return GetThreadTimes(t, &c, &e, &k, &u) ? ((uint64_t)k.dwHighDateTime << 32 | k.dwLowDateTime) + ((uint64_t)u.dwHighDateTime << 32 | u.dwLowDateTime) : 0; };
	while (next(GetCurrentProcess(), h, THREAD_ALL_ACCESS, 0, 0, &h) >= 0) if (GetThreadId(h) != GetCurrentThreadId()) all.push_back({ h, GetThreadId(h), cpu(h) });
	const double t0 = now(); const uint64_t base = (uint64_t)GetModuleHandleW(nullptr), end = base + ((IMAGE_NT_HEADERS*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew))->OptionalHeader.SizeOfImage;
	std::vector<uint64_t> last(all.size()); for (auto& t : all) last[&t - &all[0]] = t.cpu;
	while (now() - t0 < secs) { Sleep(2);
		for (size_t k = 0; k < all.size(); k++) { auto& t = all[k]; const uint64_t c0 = cpu(t.h); if (c0 == last[k]) continue; last[k] = c0;   // only threads that did something
			CONTEXT c; c.ContextFlags = CONTEXT_FULL; if (suspend(t.h) == (DWORD)-1) continue; const bool ok = context(t.h, &c); uint64_t leaf = c.Rip, in = 0;
			if (ok) for (int i = 0; i < 24 && c.Rip; i++) { if (c.Rip >= base && c.Rip < end) { in = c.Rip; break; } DWORD64 im = 0, fr = 0; void* d = nullptr; auto f = RtlLookupFunctionEntry(c.Rip, &im, nullptr); if (!f) break; RtlVirtualUnwind(UNW_FLAG_NHANDLER, im, c.Rip, f, &c, &d, &fr, nullptr); }
			ResumeThread(t.h); if (ok) { t.n++; t.at[leaf]++; if (in) t.in[in]++; } }
	}
	const double d = now() - t0;
	for (auto& t : all) { const double used = (cpu(t.h) - t.cpu) / 1e7 / d * 100; if (used < 1) continue; fprintf(stderr, "[THREAD] %lu %.0f%% of a core, %d samples\n", t.id, used, t.n);
		for (auto& a : t.at) { HMODULE m = nullptr; wchar_t w[260] = L"?"; RtlPcToFileHeader((void*)a.first, (void**)&m); if (m) GetModuleFileNameW(m, w, 260); const wchar_t* b = wcsrchr(w, L'\\'); fprintf(stderr, "[AT] %lu %ls %llx %d\n", t.id, b ? b + 1 : w, a.first - (uint64_t)m, a.second); }
		for (auto& a : t.in) fprintf(stderr, "[IN] %lu App.exe %llx %d\n", t.id, a.first - base, a.second); }
	fflush(stderr);
}

static DWORD WINAPI game(void*) {
	winrt::init_apartment();
	const fs::path local(std::wstring_view(winrt::Windows::Storage::ApplicationData::Current().LocalFolder().Path()));
	g_local = local.wstring();
	{ std::error_code le; if (!(fs::exists(local / "env.txt", le) && fs::file_size(local / "env.txt", le) > 8)) fs::rename(local / "errors.txt", local / "errors-before.txt", le); }   // the last play session's log is kept for one more start
	(void)_wfreopen((local / "log.txt").c_str(), L"w", stdout); (void)_wfreopen((local / "errors.txt").c_str(), L"w", stderr);
	SetStdHandle(STD_OUTPUT_HANDLE, (HANDLE)_get_osfhandle(_fileno(stdout))); SetStdHandle(STD_ERROR_HANDLE, (HANDLE)_get_osfhandle(_fileno(stderr)));   // or the game opens a log beside the program
	AddVectoredExceptionHandler(0, onCrash);
	AddVectoredExceptionHandler(1, onHandle);
	std::error_code e; fs::create_directories(local / "user", e); fs::create_directories(local / "saves", e);
	{   // shaders already compiled on the PC: compiling takes long on this processor
		const fs::path to = local / "user" / "cache" / "shadercache" / "4D53001E" / "d3d11-l10-1", from = fs::path(std::wstring_view(winrt::Windows::ApplicationModel::Package::Current().InstalledLocation().Path())) / "shaders";
		fs::create_directories(to, e); int n = 0; for (auto const& f : fs::directory_iterator(from, e)) if (!fs::exists(to / f.path().filename(), e) && fs::copy_file(f.path(), to / f.path().filename(), e)) n++;
		fprintf(stderr, "[XBOX] %d shaders put in place\n", n);
	}
	const bool test = fs::exists(local / "env.txt", e) && fs::file_size(local / "env.txt", e) > 8;   // test runs keep their saves apart, and start without any
	const fs::path hdd = test ? local / "test" : local; if (test) { if (!fs::exists(local / "keep.txt", e)) fs::remove_all(hdd, e); fs::create_directories(hdd / "saves", e); }   // keep.txt: the next test run goes on with the last one's saves
	set("RECOMP_USER_DIR", (local / "user").string()); set("RECOMP_SAVE_DIR", (hdd / "saves").string());
	set("RECOMP_D3D_LEVEL10", "1"); set("RECOMP_PAD_API", "xinput"); set("RECOMP_WIDESCREEN", "1"); set("RECOMP_2D_BY_DRAW", "1"); set("RECOMP_TITLE_INTERVAL", "1"); set("RECOMP_VRR", "0"); set("RECOMP_FULLSCREEN", "0"); set("RECOMP_RENDER_THREAD", "1"); set("RECOMP_RES_SCALE", "1"); set("RECOMP_FREE_PAGES", "13700"); set("RECOMP_ZERO_DELAY_SLEEP", "1"); set("RECOMP_WAIT_ANY_SKIP_NULL", "1");
	fprintf(stderr, "[XBOX] %.2f s: looking for the game\n", now());
	std::vector<fs::path> places = { local / "game" };
	try { for (auto const& d : winrt::Windows::Storage::KnownFolders::RemovableDevices().GetFoldersAsync().get()) if (!d.Path().empty()) places.push_back(fs::path(std::wstring_view(d.Path())) / "BruteForce"); }
	catch (winrt::hresult_error const& x) { fprintf(stderr, "[XBOX] USB drives: %ls\n", x.message().c_str()); }
	for (auto const& p : places) {
		HANDLE h = CreateFileFromAppW((p / "game.pak").c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr); if (h == INVALID_HANDLE_VALUE) continue;
		if (!vfs::mount(h, (p / "disc").wstring())) { fprintf(stderr, "[XBOX] %ls\\game.pak is damaged\n", p.c_str()); CloseHandle(h); continue; }
		h = CreateFileFromAppW((p / "speech.pak").c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr); if (h == INVALID_HANDLE_VALUE || !vfs::mount(h, (p / "disc").wstring())) fprintf(stderr, "[XBOX] speech.pak is missing or damaged\n");
		HANDLE c = CreateFileFromAppW((p / "cache.bin").c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (c == INVALID_HANDLE_VALUE) fprintf(stderr, "[XBOX] no cache file: error %lu\n", GetLastError()); else vfs::cacheOn(c, (hdd / "saves" / "Cache").wstring());
		set("RECOMP_GAME_DIR", (p / "disc").string()); break;
	}
	fprintf(stderr, "[XBOX] %.2f s: game found, %zu files\n", now(), vfs::tree.size()); g_hdd = hdd.wstring(); fs::create_directories(hdd / "hdd", e);
	std::ifstream env(local / "env.txt");   // for tests: NAME=value on each line
	for (std::string l; std::getline(env, l); ) { while (!l.empty() && l.back() == '\r') l.pop_back(); if (size_t q = l.find('='); q != std::string::npos && l[0] != '#') set(l.substr(0, q), l.substr(q + 1)); }
	g_timing = getenv("XBOX_TIMING") != nullptr;
	ULARGE_INTEGER space = { }; GetDiskFreeSpaceExW(local.c_str(), &space, nullptr, nullptr); fprintf(stderr, "[XBOX] free space %llu MB\n", space.QuadPart >> 20); fflush(stderr);
	if (const char* q = getenv("XBOX_SAMPLE")) { double a = 60, b = 10; sscanf(q, "%lf %lf", &a, &b); std::thread(sampler, a, b).detach(); }
	const int r = WinMain(GetModuleHandleW(nullptr), nullptr, GetCommandLineA(), 0);
	fprintf(stderr, "[XBOX] ended with %d\n", r); fflush(stderr); fflush(stdout); CoreApplication::Exit(); return 0;
}

struct App : winrt::implements<App, IFrameworkViewSource, IFrameworkView> {
	IFrameworkView CreateView() { return *this; }
	void Load(winrt::hstring const&) { }
	void Uninitialize() { }
	void Initialize(CoreApplicationView const& v) {
		v.Activated([](auto&&, auto&&) { CoreWindow::GetForCurrentThread().Activate(); });
	}
	void SetWindow(CoreWindow const& w) {
		g_window = w;
		using namespace winrt::Windows::UI::ViewManagement;
		ApplicationView::GetForCurrentView().SetDesiredBoundsMode(ApplicationViewBoundsMode::UseCoreWindow);
		w.VisibilityChanged([](auto&&, VisibilityChangedEventArgs const& a) { g_visible = a.Visible(); });
		SystemNavigationManager::GetForCurrentView().BackRequested([](auto&&, BackRequestedEventArgs const& a) { a.Handled(true); });   // B would leave the app
	}
	void Run() {
		auto w = g_window.get(); w.Activate(); w.PointerCursor(nullptr); g_never = CreateEventW(nullptr, TRUE, FALSE, nullptr);
		winrt::Windows::System::Display::DisplayRequest keep; keep.RequestActive();
		std::thread(pads).detach();
		CloseHandle(CreateThread(nullptr, 16 << 20, game, nullptr, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr));
		w.Dispatcher().ProcessEvents(CoreProcessEventsOption::ProcessUntilQuit);
	}
};
int __stdcall wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) { winrt::init_apartment(); CoreApplication::Run(winrt::make<App>()); return 0; }
