// =============================================================================
//  A make-believe ASIO sound card for the build robots, which have none. NEVER shipped.
//  2 in, 2 out, 48 kHz, 32-bit, 256 samples. Feeds a fixed test signal in, keeps what comes out,
//  and writes both to files when the app closes it. Written for this project.
//  Registers itself with regsvr32, as real drivers do.
// =============================================================================
#include <windows.h>
#include <objbase.h>
#include <olectl.h>

#include "asiosys.h"
#include "asio.h"
#include "iasiodrv.h"

#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <string>
#include <thread>
#include <vector>

namespace {

// {7E0C4C5B-9A41-4B0C-8D2E-3F6A51C0E7D4}
const CLSID kClsid = {0x7e0c4c5b, 0x9a41, 0x4b0c, {0x8d, 0x2e, 0x3f, 0x6a, 0x51, 0xc0, 0xe7, 0xd4}};
constexpr wchar_t kClsidText[] = L"{7E0C4C5B-9A41-4B0C-8D2E-3F6A51C0E7D4}", kName[] = L"HEM Test ASIO";
constexpr long kBlock = 256;
HMODULE gModule = nullptr;

class Driver final : public IASIO {
public:
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        if (id != IID_IUnknown && id != kClsid) { *out = nullptr; return E_NOINTERFACE; }
        *out = this;
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG n = --refs_;
        if (n == 0) { stop(); delete this; }
        return n;
    }
    ASIOBool init(void*) override { return ASIOTrue; }
    void getDriverName(char* n) override { strcpy_s(n, 32, "HEM Test ASIO"); }
    long getDriverVersion() override { return 1; }
    void getErrorMessage(char* s) override { strcpy_s(s, 32, "none"); }
    ASIOError start() override {
        if (!cb_) return ASE_NotPresent;
        run_ = true;
        thread_ = std::thread([this] { loop(); });
        return ASE_OK;
    }
    ASIOError stop() override {
        run_ = false;
        if (thread_.joinable()) { thread_.join(); write(); }
        return ASE_OK;
    }
    ASIOError getChannels(long* i, long* o) override { *i = *o = 2; return ASE_OK; }
    ASIOError getLatencies(long* i, long* o) override { *i = *o = kBlock; return ASE_OK; }
    ASIOError getBufferSize(long* lo, long* hi, long* pref, long* gran) override { *lo = *hi = *pref = kBlock; *gran = 0; return ASE_OK; }
    ASIOError canSampleRate(ASIOSampleRate r) override { return r == 48000.0 ? ASE_OK : ASE_NoClock; }
    ASIOError getSampleRate(ASIOSampleRate* r) override { *r = 48000.0; return ASE_OK; }
    ASIOError setSampleRate(ASIOSampleRate r) override { return canSampleRate(r); }
    ASIOError getClockSources(ASIOClockSource* c, long* n) override { c->index = 0; c->associatedChannel = c->associatedGroup = -1; c->isCurrentSource = ASIOTrue; strcpy_s(c->name, "Internal"); *n = 1; return ASE_OK; }
    ASIOError setClockSource(long) override { return ASE_OK; }
    ASIOError getSamplePosition(ASIOSamples* s, ASIOTimeStamp* t) override { *s = {}; *t = {}; return ASE_OK; }
    ASIOError getChannelInfo(ASIOChannelInfo* c) override {
        if (c->channel < 0 || c->channel > 1) return ASE_InvalidParameter;
        c->isActive = ASIOTrue;
        c->channelGroup = 0;
        c->type = ASIOSTInt32LSB;
        sprintf_s(c->name, "%s %ld", c->isInput ? "In" : "Out", c->channel + 1);
        return ASE_OK;
    }
    ASIOError createBuffers(ASIOBufferInfo* b, long n, long size, ASIOCallbacks* cb) override {
        if (size != kBlock) return ASE_InvalidMode;
        for (long i = 0; i < n; ++i) {
            auto& pair = b[i].isInput ? in_ : out_;
            if (b[i].channelNum < 0 || b[i].channelNum > 1) return ASE_InvalidParameter;
            auto& ch = pair[static_cast<std::size_t>(b[i].channelNum)];
            b[i].buffers[0] = ch[0].data();
            b[i].buffers[1] = ch[1].data();
        }
        cb_ = cb;
        return ASE_OK;
    }
    ASIOError disposeBuffers() override { stop(); cb_ = nullptr; return ASE_OK; }
    ASIOError controlPanel() override { return ASE_NotPresent; }
    ASIOError future(long, void*) override { return ASE_InvalidParameter; }
    ASIOError outputReady() override { return ASE_NotPresent; }

private:
    void loop() {
        std::uint32_t rng = 0x5EED1234u;
        double last = 0;
        std::uint64_t t = 0;
        const auto start = ::GetTickCount64();
        for (long index = 0; run_; index ^= 1) {
            for (long i = 0; i < kBlock; ++i, ++t) {
                rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
                const double noise = rng / 2147483648.0 - 1.0, bright = 0.5 * (noise - last), s = static_cast<double>(t) / 48000.0;
                last = noise;
                const double v = 0.3 * std::sin(1130.97 * s) + (std::fmod(s, 0.5) > 0.35 ? 0.6 * bright : 0.0);
                in_[0][static_cast<std::size_t>(index)][static_cast<std::size_t>(i)] = static_cast<std::int32_t>(v * 2147483647.0);
                in_[1][static_cast<std::size_t>(index)][static_cast<std::size_t>(i)] = static_cast<std::int32_t>(0.5 * v * 2147483647.0);
            }
            cb_->bufferSwitch(index, ASIOTrue);
            for (std::size_t i = 0; i < kBlock; ++i)
                for (std::size_t c = 0; c < 2; ++c) { heardIn_.push_back(in_[c][static_cast<std::size_t>(index)][i]); heardOut_.push_back(out_[c][static_cast<std::size_t>(index)][i]); }
            while (run_ && (::GetTickCount64() - start) * 48 < t) ::Sleep(1);   // real-time speed
        }
    }
    void write() {
        char* dir = nullptr;
        std::size_t len = 0;
        if (_dupenv_s(&dir, &len, "HSC_ASIO_RECORD") != 0 || !dir) return;
        for (const auto& [name, data] : {std::pair{"\\in.raw", &heardIn_}, std::pair{"\\out.raw", &heardOut_}}) {
            FILE* f = nullptr;
            if (fopen_s(&f, (std::string(dir) + name).c_str(), "wb") == 0 && f) { fwrite(data->data(), 4, data->size(), f); fclose(f); }
        }
        free(dir);
    }

    std::atomic<ULONG> refs_{0};
    std::array<std::array<std::array<std::int32_t, kBlock>, 2>, 2> in_{}, out_{};
    std::vector<std::int32_t> heardIn_, heardOut_;
    ASIOCallbacks* cb_ = nullptr;
    std::atomic<bool> run_{false};
    std::thread thread_;
};

class Maker final : public IClassFactory {
public:
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        if (id != IID_IUnknown && id != IID_IClassFactory) { *out = nullptr; return E_NOINTERFACE; }
        *out = this;
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return 2; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    HRESULT STDMETHODCALLTYPE CreateInstance(IUnknown* outer, REFIID id, void** out) override {
        if (outer) return CLASS_E_NOAGGREGATION;
        auto* d = new (std::nothrow) Driver;
        if (!d) return E_OUTOFMEMORY;
        d->AddRef();
        const HRESULT hr = d->QueryInterface(id, out);
        d->Release();
        return hr;
    }
    HRESULT STDMETHODCALLTYPE LockServer(BOOL) override { return S_OK; }
};

bool put(const std::wstring& key, const wchar_t* name, const std::wstring& value) {
    return ::RegSetKeyValueW(HKEY_LOCAL_MACHINE, key.c_str(), name, REG_SZ, value.c_str(), static_cast<DWORD>((value.size() + 1) * 2)) == ERROR_SUCCESS;
}

} // namespace

BOOL WINAPI DllMain(HINSTANCE h, DWORD why, LPVOID) {
    if (why == DLL_PROCESS_ATTACH) gModule = h;
    return TRUE;
}
STDAPI DllGetClassObject(REFCLSID c, REFIID id, LPVOID* out) {
    static Maker maker;
    if (c != kClsid) return CLASS_E_CLASSNOTAVAILABLE;
    return maker.QueryInterface(id, out);
}
STDAPI DllCanUnloadNow() { return S_FALSE; }
STDAPI DllRegisterServer() {
    wchar_t path[MAX_PATH]{};
    ::GetModuleFileNameW(gModule, path, MAX_PATH);
    const std::wstring cls = std::wstring(L"SOFTWARE\\Classes\\CLSID\\") + kClsidText, asio = std::wstring(L"SOFTWARE\\ASIO\\") + kName;
    return put(cls, nullptr, kName) && put(cls + L"\\InprocServer32", nullptr, path) && put(cls + L"\\InprocServer32", L"ThreadingModel", L"Apartment") &&
           put(asio, L"CLSID", kClsidText) && put(asio, L"Description", kName) ? S_OK : E_FAIL;
}
STDAPI DllUnregisterServer() {
    ::RegDeleteTreeW(HKEY_LOCAL_MACHINE, (std::wstring(L"SOFTWARE\\Classes\\CLSID\\") + kClsidText).c_str());
    ::RegDeleteTreeW(HKEY_LOCAL_MACHINE, (std::wstring(L"SOFTWARE\\ASIO\\") + kName).c_str());
    return S_OK;
}
