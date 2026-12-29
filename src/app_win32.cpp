#include "win_input.h"

#include <array>
#include <cstring>
#include <filesystem>
#include <string>
#include <system_error>

#include "config_io.h"
#include "macro_core.h"
#include "macro_engine.h"

namespace {

// ---------------------------------------------------------------------------
// Palette & constantes
// ---------------------------------------------------------------------------

constexpr COLORREF kBg = RGB(0x0E, 0x11, 0x16);
constexpr COLORREF kCard = RGB(0x17, 0x1C, 0x24);
constexpr COLORREF kCardBorder = RGB(0x27, 0x30, 0x3C);
constexpr COLORREF kChip = RGB(0x20, 0x27, 0x32);
constexpr COLORREF kChipBorder = RGB(0x35, 0x40, 0x4E);
constexpr COLORREF kChipFixed = RGB(0x1A, 0x20, 0x29);
constexpr COLORREF kAccent = RGB(0xE5, 0x48, 0x4D);
constexpr COLORREF kText = RGB(0xF2, 0xF4, 0xF7);
constexpr COLORREF kTextSoft = RGB(0xC3, 0xCB, 0xD6);
constexpr COLORREF kMuted = RGB(0x8B, 0x95, 0xA5);
constexpr COLORREF kGreen = RGB(0x3F, 0xD1, 0x7C);
constexpr COLORREF kOrange = RGB(0xF5, 0xA5, 0x24);

constexpr COLORREF kPillActiveBg = RGB(0x16, 0x30, 0x23);
constexpr COLORREF kPillActiveBorder = RGB(0x2B, 0x6E, 0x4A);
constexpr COLORREF kPillActiveText = RGB(0xB7, 0xF5, 0xD1);
constexpr COLORREF kPillPausedBg = RGB(0x3A, 0x24, 0x16);
constexpr COLORREF kPillPausedBorder = RGB(0x7A, 0x4A, 0x22);
constexpr COLORREF kPillPausedText = RGB(0xFF, 0xD9, 0xA8);
constexpr COLORREF kBadgeBg = RGB(0x3A, 0x1D, 0x22);
constexpr COLORREF kBadgeBorder = RGB(0x52, 0x29, 0x30);
constexpr COLORREF kBadgeText = RGB(0xFF, 0x8A, 0x8E);

constexpr wchar_t kWindowClass[] = L"DaHoodMacroWindow";
#ifdef DH_TEST_ALLOW_INJECTED
// Le build de smoke test peut tourner à côté de l'application normale.
constexpr wchar_t kMutexName[] = L"DaHoodMacroTest_SingleInstance";
#else
constexpr wchar_t kMutexName[] = L"DaHoodMacro_SingleInstance";
#endif
constexpr wchar_t kAppVersion[] = L"v1.1";
constexpr int kAppIconId = 101; // ressource ICON de src/app.rc
constexpr UINT_PTR kTimerId = 1;
constexpr size_t kHookQueueCapacity = 64;
// Les événements d'un même appui (down puis up injectés ou tapés très vite)
// sont drainés ensemble : on laisse une petite fenêtre de regroupement.
constexpr ULONGLONG kHookCoalesceMs = 20;

// En build normal, les événements injectés (par nous ou un autre outil) sont
// ignorés par nos hooks. Le build de smoke test (-DDH_TEST_ALLOW_INJECTED)
// n'accepte au contraire que les événements injectés : il est piloté par
// SendInput et reste insensible aux frappes et clics réels pendant le test.
bool shouldIgnoreHookEvent(bool injected) {
#ifdef DH_TEST_ALLOW_INJECTED
    return !injected;
#else
    return injected;
#endif
}

enum class HitId { None, Toggle, TriggerOnce, OnceKey1, OnceKey2, TriggerHold };

bool fontFamilyExists(const wchar_t* name) {
    HDC dc = GetDC(nullptr);
    if (!dc) {
        return false;
    }
    LOGFONTW lf{};
    lf.lfCharSet = DEFAULT_CHARSET;
    lstrcpynW(lf.lfFaceName, name, LF_FACESIZE);
    bool found = false;
    EnumFontFamiliesExW(
        dc, &lf,
        [](const LOGFONTW*, const TEXTMETRICW*, DWORD, LPARAM lp) -> int {
            *reinterpret_cast<bool*>(lp) = true;
            return 0;
        },
        reinterpret_cast<LPARAM>(&found), 0);
    ReleaseDC(nullptr, dc);
    return found;
}

// ---------------------------------------------------------------------------
// Petits helpers GDI
// ---------------------------------------------------------------------------

void fillRoundRect(HDC dc, const RECT& r, int radius, COLORREF fill, COLORREF border, int borderWidth) {
    HBRUSH brush = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, borderWidth, border);
    HGDIOBJ oldBrush = SelectObject(dc, brush);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    RoundRect(dc, r.left, r.top, r.right, r.bottom, radius * 2, radius * 2);
    SelectObject(dc, oldPen);
    SelectObject(dc, oldBrush);
    DeleteObject(pen);
    DeleteObject(brush);
}

void fillEllipse(HDC dc, const RECT& r, COLORREF fill) {
    HBRUSH brush = CreateSolidBrush(fill);
    HGDIOBJ oldBrush = SelectObject(dc, brush);
    HGDIOBJ oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
    Ellipse(dc, r.left, r.top, r.right, r.bottom);
    SelectObject(dc, oldPen);
    SelectObject(dc, oldBrush);
    DeleteObject(brush);
}

void drawText(HDC dc, HFONT font, COLORREF color, const std::wstring& text, RECT r, UINT format) {
    HGDIOBJ oldFont = SelectObject(dc, font);
    const int oldMode = SetBkMode(dc, TRANSPARENT);
    const COLORREF oldColor = SetTextColor(dc, color);
    DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &r, format);
    SetTextColor(dc, oldColor);
    SetBkMode(dc, oldMode);
    SelectObject(dc, oldFont);
}

void applyDarkTitleBar(HWND hwnd) {
    HMODULE dwm = LoadLibraryW(L"dwmapi.dll");
    if (!dwm) {
        return;
    }
    using DwmSetWindowAttributeFn = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
    FARPROC proc = GetProcAddress(dwm, "DwmSetWindowAttribute");
    DwmSetWindowAttributeFn setAttr = nullptr;
    static_assert(sizeof(setAttr) == sizeof(proc), "FARPROC size mismatch");
    std::memcpy(&setAttr, &proc, sizeof(setAttr));
    if (setAttr) {
        BOOL dark = TRUE;
        // 20 = DWMWA_USE_IMMERSIVE_DARK_MODE (Win10 2004+), 19 = builds antérieurs.
        if (FAILED(setAttr(hwnd, 20, &dark, sizeof(dark)))) {
            setAttr(hwnd, 19, &dark, sizeof(dark));
        }
    }
    FreeLibrary(dwm);
}

// ---------------------------------------------------------------------------
// Application
// ---------------------------------------------------------------------------

struct App {
    dh::SendInputSink sink;
    dh::Config config;
    dh::MacroEngine engine;

    std::filesystem::path configPath;
    HWND hwnd = nullptr;
    HHOOK kbHook = nullptr;
    HHOOK mouseHook = nullptr;

    bool capturing = false;
    dh::CaptureTarget captureTarget = dh::CaptureTarget::TriggerOnce;
    HitId hovered = HitId::None;
    std::wstring transientStatus;
    DWORD ignoreLeftDownUntil = 0; // anti double-clic après capture d'un clic gauche

    int dpi = 96;
    HFONT titleFont = nullptr;
    HFONT logoFont = nullptr;
    HFONT cardTitleFont = nullptr;
    HFONT labelFont = nullptr;
    HFONT bodyFont = nullptr;
    HFONT chipFont = nullptr;
    HFONT smallFont = nullptr;
    HFONT pillFont = nullptr;

    // Layout logique (base 96 dpi), converti par S() au dessin.
    RECT hitToggle{428, 24, 612, 60};
    RECT cardOnce{24, 84, 616, 330};
    RECT badgeOnce{416, 102, 592, 128};
    RECT hitTriggerOnce{48, 168, 248, 212};
    RECT chipPeriod{48, 246, 108, 290};
    RECT hitOnceKey1{198, 246, 266, 290};
    RECT hitOnceKey2{356, 246, 424, 290};
    RECT cardHold{24, 346, 616, 554};
    RECT badgeHold{416, 364, 592, 390};
    RECT hitTriggerHold{48, 430, 248, 474};
    RECT chipHoldS{48, 490, 104, 524};
    RECT chipHoldX{128, 490, 184, 524};

    bool lastOnce = false;
    bool lastHold = false;

    // Événements bruts des hooks, traités ensuite par la boucle de messages.
    struct HookEvent {
        bool mouse = false;
        bool pressed = false;
        bool overOwn = false; // souris : appui sur notre fenêtre, hors capture
        dh::KeyId key = 0;
        ULONGLONG time = 0;
    };
    std::array<HookEvent, kHookQueueCapacity> hookQueue{};
    size_t hookQueueRead = 0;
    size_t hookQueueWrite = 0;
    size_t hookQueueCount = 0;

    App() : engine(sink, config) {}

    int S(int v) const { return MulDiv(v, dpi, 96); }

    int lineW() const {
        const int v = S(1);
        return v < 1 ? 1 : v;
    }

    RECT scaled(const RECT& r) const {
        return RECT{S(r.left), S(r.top), S(r.right), S(r.bottom)};
    }

    void invalidate() {
        if (hwnd) {
            InvalidateRect(hwnd, nullptr, FALSE);
        }
    }

    void syncActivity() {
        lastOnce = engine.isOnceRunning();
        lastHold = engine.isHolding();
    }

    // ----- Polices ---------------------------------------------------------

    HFONT makeFont(int logicalHeight, int weight, const wchar_t* face) const {
        return CreateFontW(-S(logicalHeight), 0, 0, 0, weight, FALSE, FALSE, FALSE,
                           DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                           CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, face);
    }

    void createFonts() {
        const wchar_t* face = fontFamilyExists(L"Bahnschrift") ? L"Bahnschrift" : L"Segoe UI";
        titleFont = makeFont(40, FW_BOLD, face);
        logoFont = makeFont(18, FW_BOLD, face);
        cardTitleFont = makeFont(19, FW_SEMIBOLD, face);
        labelFont = makeFont(11, FW_SEMIBOLD, face);
        bodyFont = makeFont(13, FW_NORMAL, face);
        chipFont = makeFont(15, FW_SEMIBOLD, face);
        smallFont = makeFont(12, FW_NORMAL, face);
        pillFont = makeFont(12, FW_SEMIBOLD, face);
    }

    void destroyFonts() {
        HFONT* fonts[] = {&titleFont, &logoFont, &cardTitleFont, &labelFont, &bodyFont, &chipFont, &smallFont, &pillFont};
        for (HFONT* f : fonts) {
            if (*f) {
                DeleteObject(*f);
                *f = nullptr;
            }
        }
    }

    // ----- Dessin ----------------------------------------------------------

    void paint(HDC target) {
        RECT client;
        GetClientRect(hwnd, &client);
        const int w = client.right - client.left;
        const int h = client.bottom - client.top;
        if (w <= 0 || h <= 0) {
            return;
        }

        HDC dc = CreateCompatibleDC(target);
        HBITMAP bmp = CreateCompatibleBitmap(target, w, h);
        HGDIOBJ oldBmp = SelectObject(dc, bmp);

        HBRUSH bgBrush = CreateSolidBrush(kBg);
        FillRect(dc, &client, bgBrush);
        DeleteObject(bgBrush);

        drawHeader(dc);
        drawOnceCard(dc);
        drawHoldCard(dc);
        drawFooter(dc);

        BitBlt(target, 0, 0, w, h, dc, 0, 0, SRCCOPY);

        SelectObject(dc, oldBmp);
        DeleteObject(bmp);
        DeleteDC(dc);
    }

    void drawLogo(HDC dc, const RECT& r) {
        fillRoundRect(dc, r, S(12), kAccent, RGB(0xB8, 0x32, 0x38), lineW());
        drawText(dc, logoFont, RGB(0xFF, 0xFF, 0xFF), L"906", r,
                 DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    void drawHeader(HDC dc) {
        const RECT logoRect = scaled(RECT{28, 14, 72, 58});
        drawLogo(dc, logoRect);

        const int left = logoRect.right + S(14);
        const int top = S(12);
        const int bottom = S(68);
        SelectObject(dc, titleFont);
        SIZE w1{}, w2{};
        GetTextExtentPoint32W(dc, L"DAHOOD", 6, &w1);
        GetTextExtentPoint32W(dc, L"MACRO", 5, &w2);
        const int x1 = left;
        const int x2 = x1 + w1.cx + S(10);
        const int x3 = x2 + w2.cx + S(8);

        RECT r1{x1, top, x2 + S(4), bottom};
        drawText(dc, titleFont, kAccent, L"DAHOOD", r1, DT_LEFT | DT_BOTTOM | DT_SINGLELINE);
        RECT r2{x2, top, x3 + S(4), bottom};
        drawText(dc, titleFont, kTextSoft, L"MACRO", r2, DT_LEFT | DT_BOTTOM | DT_SINGLELINE);
        RECT r3{x3, top, x3 + S(80), bottom - S(5)};
        drawText(dc, smallFont, kMuted, kAppVersion, r3, DT_LEFT | DT_BOTTOM | DT_SINGLELINE);

        drawToggle(dc);
    }

    void drawToggle(HDC dc) {
        const bool active = engine.enabled();
        const RECT r = scaled(hitToggle);
        const int radius = (r.bottom - r.top) / 2;
        COLORREF fill = active ? kPillActiveBg : kPillPausedBg;
        COLORREF border = active ? kPillActiveBorder : kPillPausedBorder;
        const COLORREF dot = active ? kGreen : kOrange;
        const COLORREF textCol = active ? kPillActiveText : kPillPausedText;
        if (hovered == HitId::Toggle && !capturing) {
            border = kAccent;
        }
        fillRoundRect(dc, r, radius, fill, border, lineW());

        const int dotR = S(4) < 2 ? 2 : S(4);
        const int cy = (r.top + r.bottom) / 2;
        const int cx = r.left + S(18);
        RECT dotRect{cx - dotR, cy - dotR, cx + dotR, cy + dotR};
        fillEllipse(dc, dotRect, dot);

        drawText(dc, pillFont, textCol, active ? L"MACROS ACTIVES" : L"MACROS EN PAUSE", r,
                 DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    void drawBadge(HDC dc, const RECT& logicalRect, const wchar_t* text, bool active = false) {
        const RECT r = scaled(logicalRect);
        fillRoundRect(dc, r, S(8), active ? kPillActiveBg : kBadgeBg,
                      active ? kPillActiveBorder : kBadgeBorder, lineW());
        drawText(dc, labelFont, active ? kPillActiveText : kBadgeText, text, r,
                 DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    std::wstring waitLabel(int ms) const {
        return L"\u2192 " + std::to_wstring(ms) + L" ms";
    }

    void drawChipBox(HDC dc, const RECT& logicalRect, const std::wstring& label, bool hoveredChip,
                     bool captureTarget, bool fixed) {
        RECT r = scaled(logicalRect);
        const COLORREF fill = fixed ? kChipFixed : kChip;
        COLORREF border = fixed ? kCardBorder : kChipBorder;
        COLORREF textCol = fixed ? kMuted : kText;
        if (!fixed && (hoveredChip || captureTarget)) {
            border = kAccent;
            if (captureTarget) {
                textCol = kAccent;
            }
        }
        fillRoundRect(dc, r, S(10), fill, border, lineW());
        drawText(dc, chipFont, textCol, label, r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    void drawChip(HDC dc, const RECT& logicalRect, const std::wstring& label, HitId hit,
                  dh::CaptureTarget target) {
        const bool isCapture = capturing && captureTarget == target;
        const bool isHover = !capturing && hovered == hit;
        drawChipBox(dc, logicalRect, label, isHover, isCapture, false);
    }

    void drawOnceCard(HDC dc) {
        fillRoundRect(dc, scaled(cardOnce), S(16), kCard, kCardBorder, lineW());
        drawText(dc, cardTitleFont, kText, L"MACRO 1 \u00B7 DAHOOD", scaled(RECT{48, 102, 404, 128}),
                 DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        const bool onceActive = engine.isOnceRunning();
        drawBadge(dc, badgeOnce, onceActive ? L"MACRO 1 EN COURS" : L"UNE FOIS \u00C0 L'APPUI",
                  onceActive);

        drawText(dc, labelFont, kMuted, L"D\u00C9CLENCHEUR", scaled(RECT{48, 144, 300, 160}),
                 DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        drawChip(dc, hitTriggerOnce, dh::keyDisplayName(config.triggerOnce), HitId::TriggerOnce,
                 dh::CaptureTarget::TriggerOnce);
        drawText(dc, smallFont, kMuted, L"Clique pour changer la touche", scaled(RECT{264, 168, 592, 212}),
                 DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        drawText(dc, labelFont, kMuted, L"S\u00C9QUENCE", scaled(RECT{48, 222, 300, 238}),
                 DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        drawChipBox(dc, chipPeriod, L".", false, false, true);
        drawText(dc, smallFont, kMuted, waitLabel(dh::kOnceWaitBeforeKey1Ms),
                 scaled(RECT{114, 246, 196, 290}), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        drawChip(dc, hitOnceKey1, dh::keyDisplayName(config.onceKey1), HitId::OnceKey1,
                 dh::CaptureTarget::OnceKey1);
        drawText(dc, smallFont, kMuted, waitLabel(dh::kOnceWaitBeforeKey2Ms),
                 scaled(RECT{272, 246, 354, 290}), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        drawChip(dc, hitOnceKey2, dh::keyDisplayName(config.onceKey2), HitId::OnceKey2,
                 dh::CaptureTarget::OnceKey2);

        const std::wstring key1 = dh::keyDisplayName(config.onceKey1);
        const std::wstring key2 = dh::keyDisplayName(config.onceKey2);
        drawText(dc, smallFont, kMuted,
                 L"Touches " + key1 + L" et " + key2 + L" modifiables \u00B7 " + key1 +
                     L" = n\u00B0 de l'emote Moon Walk",
                 scaled(RECT{48, 300, 592, 318}), DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }

    void drawHoldCard(HDC dc) {
        fillRoundRect(dc, scaled(cardHold), S(16), kCard, kCardBorder, lineW());
        drawText(dc, cardTitleFont, kText, L"MACRO 2 \u00B7 RUN DAHOOD", scaled(RECT{48, 364, 404, 390}),
                 DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        const bool holdActive = engine.isHolding();
        drawBadge(dc, badgeHold, holdActive ? L"MACRO 2 EN COURS" : L"TANT QUE MAINTENU",
                  holdActive);

        drawText(dc, labelFont, kMuted, L"ACTIVATION", scaled(RECT{48, 406, 300, 422}),
                 DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        drawChip(dc, hitTriggerHold, dh::keyDisplayName(config.triggerHold), HitId::TriggerHold,
                 dh::CaptureTarget::TriggerHold);
        drawText(dc, smallFont, kMuted, L"Clique pour changer le bouton", scaled(RECT{264, 430, 592, 474}),
                 DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        drawChipBox(dc, chipHoldS, L"S", false, false, true);
        drawText(dc, labelFont, kMuted, L"+", scaled(RECT{104, 490, 128, 524}),
                 DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        drawChipBox(dc, chipHoldX, L"X", false, false, true);
        drawText(dc, smallFont, kMuted, L"maintenus tant que le bouton est enfonc\u00E9",
                 scaled(RECT{196, 490, 592, 524}), DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        drawText(dc, smallFont, kMuted, L"Seul le bouton d'activation est modifiable",
                 scaled(RECT{48, 526, 592, 544}), DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }

    std::wstring statusText() const {
        if (capturing) {
            if (captureTarget == dh::CaptureTarget::OnceKey1 || captureTarget == dh::CaptureTarget::OnceKey2) {
                return L"Appuie sur une touche du clavier\u2026 (\u00C9chap pour annuler)";
            }
            return L"Appuie sur une touche ou un bouton de souris\u2026 (\u00C9chap pour annuler)";
        }
        if (!engine.enabled()) {
            return L"Macros en pause \u2014 clique sur la pastille pour r\u00E9activer.";
        }
        if (engine.isOnceRunning()) {
            return L"Macro 1 en cours\u2026";
        }
        if (engine.isHolding()) {
            return L"Macro 2 en cours\u2026 (S + X maintenus)";
        }
        if (!transientStatus.empty()) {
            return transientStatus;
        }
        return L"Pr\u00EAt.";
    }

    void drawFooter(HDC dc) {
        const bool activeVisual = !capturing && (engine.isOnceRunning() || engine.isHolding());
        const COLORREF col = capturing ? kOrange : (activeVisual ? kGreen : kMuted);
        const int rightBound = capturing ? 612 : 432;
        drawText(dc, bodyFont, col, statusText(), scaled(RECT{28, 568, rightBound, 598}),
                 DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        if (!capturing) {
            drawText(dc, smallFont, kMuted, L"Fin = tout arr\u00EAter", scaled(RECT{436, 568, 612, 598}),
                     DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        }
    }

    // ----- Souris / clavier (interface) -------------------------------------

    HitId hitTest(int lx, int ly) const {
        const POINT p{lx, ly};
        if (PtInRect(&hitToggle, p)) return HitId::Toggle;
        if (PtInRect(&hitTriggerOnce, p)) return HitId::TriggerOnce;
        if (PtInRect(&hitOnceKey1, p)) return HitId::OnceKey1;
        if (PtInRect(&hitOnceKey2, p)) return HitId::OnceKey2;
        if (PtInRect(&hitTriggerHold, p)) return HitId::TriggerHold;
        return HitId::None;
    }

    void updateCursor() {
        const bool hand = !capturing && hovered != HitId::None;
        SetCursor(LoadCursorW(nullptr, hand ? IDC_HAND : IDC_ARROW));
    }

    void onMouseMove(int x, int y) {
        TRACKMOUSEEVENT tme{};
        tme.cbSize = sizeof(tme);
        tme.dwFlags = TME_LEAVE;
        tme.hwndTrack = hwnd;
        TrackMouseEvent(&tme);

        const HitId hit = hitTest(MulDiv(x, 96, dpi), MulDiv(y, 96, dpi));
        if (hit != hovered) {
            hovered = hit;
            invalidate();
        }
        updateCursor();
    }

    void onMouseLeave() {
        if (hovered != HitId::None) {
            hovered = HitId::None;
            invalidate();
        }
    }

    void onLeftDown(int x, int y) {
        if (capturing) {
            return; // capture modale : le clic a déjà été traité par le hook
        }
        if (static_cast<LONG>(ignoreLeftDownUntil - GetTickCount()) > 0) {
            return; // clic qui vient de servir à capturer le bouton gauche
        }
        switch (hitTest(MulDiv(x, 96, dpi), MulDiv(y, 96, dpi))) {
        case HitId::Toggle:
            engine.setEnabled(!engine.enabled());
            transientStatus.clear();
            syncActivity();
            invalidate();
            break;
        case HitId::TriggerOnce:
            beginCapture(dh::CaptureTarget::TriggerOnce);
            break;
        case HitId::OnceKey1:
            beginCapture(dh::CaptureTarget::OnceKey1);
            break;
        case HitId::OnceKey2:
            beginCapture(dh::CaptureTarget::OnceKey2);
            break;
        case HitId::TriggerHold:
            beginCapture(dh::CaptureTarget::TriggerHold);
            break;
        case HitId::None:
            break;
        }
    }

    // ----- Capture & hooks --------------------------------------------------

    void beginCapture(dh::CaptureTarget target) {
        engine.releaseAll();
        syncActivity();
        capturing = true;
        captureTarget = target;
        transientStatus.clear();
        invalidate();
    }

    void finishCapture(dh::KeyId key) {
        dh::Config next = config;
        const dh::CaptureResult result = dh::applyCapturedKey(next, captureTarget, key);
        switch (result) {
        case dh::CaptureResult::Applied:
            capturing = false;
            config = next;
            engine.setConfig(config);
            syncActivity();
            (void)dh::saveConfigFile(configPath, config);
            transientStatus = L"Touche enregistr\u00E9e.";
            break;
        case dh::CaptureResult::IgnoredNotKeyboard:
            transientStatus = L"Touche clavier requise pour cette case.";
            break; // on reste en capture
        case dh::CaptureResult::IgnoredReservedPanic:
            capturing = false;
            transientStatus = L"La touche Fin est r\u00E9serv\u00E9e (panique).";
            break;
        case dh::CaptureResult::IgnoredDuplicateTrigger:
            capturing = false;
            transientStatus = L"D\u00E9j\u00E0 utilis\u00E9e par l'autre macro.";
            break;
        }
        invalidate();
    }

    bool isPointOverOwnWindow(POINT pt) const {
        HWND h = WindowFromPoint(pt);
        if (!h) {
            return false;
        }
        DWORD pid = 0;
        GetWindowThreadProcessId(h, &pid);
        return pid == GetCurrentProcessId();
    }

    void handleKeyboard(dh::KeyId vk, bool down) {
        if (capturing) {
            if (!down) {
                return;
            }
            if (vk == dh::kCancelKey) {
                capturing = false;
                transientStatus = L"Modification annul\u00E9e.";
                invalidate();
            } else {
                finishCapture(vk);
            }
            return;
        }
        if (down && vk == dh::kPanicKey) {
            engine.setEnabled(false);
            transientStatus = L"Tout est arr\u00EAt\u00E9.";
            syncActivity();
            invalidate();
            return;
        }
        if (down) {
            engine.onKeyDown(vk, GetTickCount64());
        } else {
            engine.onKeyUp(vk);
        }
    }

    void handleMouse(dh::KeyId key, bool pressed) {
        if (capturing) {
            if (!pressed) {
                return;
            }
            if (key == dh::kMouseLeft) {
                // Le WM_LBUTTONDOWN correspondant ne doit pas rouvrir de capture.
                ignoreLeftDownUntil = GetTickCount() + 150;
            }
            if (captureTarget == dh::CaptureTarget::TriggerOnce ||
                captureTarget == dh::CaptureTarget::TriggerHold) {
                finishCapture(key);
            } else {
                transientStatus = L"Touche clavier requise pour cette case.";
                invalidate();
            }
            return;
        }
        if (pressed) {
            engine.onKeyDown(key, GetTickCount64());
        } else {
            engine.onKeyUp(key);
        }
    }

    void onTimer() {
        const ULONGLONG now = GetTickCount64();
        drainHookEvents(now);
        engine.tick(now);
        const bool once = engine.isOnceRunning();
        const bool hold = engine.isHolding();
        if (once != lastOnce || hold != lastHold) {
            lastOnce = once;
            lastHold = hold;
            if (once || hold) {
                transientStatus.clear();
            }
            invalidate();
        }
    }

    // ----- File d'événements des hooks --------------------------------------
    //
    // Les hooks bas niveau ne doivent pas appeler SendInput eux-mêmes : les
    // événements sont mis en file puis traités par le timer (10 ms) après une
    // courte fenêtre de regroupement (kHookCoalesceMs). L'appui déclencheur
    // est ainsi propagé à l'application au premier plan et aux autres hooks
    // avant que la séquence générée ne parte ; pour un appui bref (down+up
    // dans la fenêtre), le relâchement est propagé lui aussi avant la sortie.

    void enqueueHookEvent(const HookEvent& ev) {
        if (hookQueueCount == hookQueue.size()) {
            return; // file saturée (ne devrait pas arriver) : événement abandonné
        }
        hookQueue[hookQueueWrite] = ev;
        hookQueue[hookQueueWrite].time = GetTickCount64();
        hookQueueWrite = (hookQueueWrite + 1) % hookQueue.size();
        ++hookQueueCount;
    }

    void enqueueKey(dh::KeyId vk, bool down) {
        HookEvent ev;
        ev.mouse = false;
        ev.pressed = down;
        ev.key = vk;
        enqueueHookEvent(ev);
    }

    void enqueueMouse(dh::KeyId key, bool pressed, bool overOwn) {
        HookEvent ev;
        ev.mouse = true;
        ev.pressed = pressed;
        ev.overOwn = overOwn;
        ev.key = key;
        enqueueHookEvent(ev);
    }

    void drainHookEvents(ULONGLONG now) {
        while (hookQueueCount > 0) {
            const HookEvent& front = hookQueue[hookQueueRead];
            if (now - front.time < kHookCoalesceMs) {
                break; // laisse le temps aux événements liés d'arriver
            }
            const HookEvent ev = front;
            hookQueueRead = (hookQueueRead + 1) % hookQueue.size();
            --hookQueueCount;
            if (ev.mouse) {
                if (ev.overOwn) {
                    continue; // clic sur notre propre interface : pas une macro
                }
                handleMouse(ev.key, ev.pressed);
            } else {
                handleKeyboard(ev.key, ev.pressed);
            }
        }
    }
};

App* g_app = nullptr;

LRESULT CALLBACK keyboardHookProc(int nCode, WPARAM wParam, LPARAM lParam) {
    if (nCode == HC_ACTION && g_app) {
        const auto* kb = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lParam);
        const bool injected = (kb->flags & LLKHF_INJECTED) != 0;
        if (!shouldIgnoreHookEvent(injected)) {
            if (wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN) {
                g_app->enqueueKey(static_cast<dh::KeyId>(kb->vkCode), true);
            } else if (wParam == WM_KEYUP || wParam == WM_SYSKEYUP) {
                g_app->enqueueKey(static_cast<dh::KeyId>(kb->vkCode), false);
            }
        }
    }
    return CallNextHookEx(nullptr, nCode, wParam, lParam);
}

LRESULT CALLBACK mouseHookProc(int nCode, WPARAM wParam, LPARAM lParam) {
    if (nCode == HC_ACTION && g_app) {
        const auto* ms = reinterpret_cast<const MSLLHOOKSTRUCT*>(lParam);
        const bool injected = (ms->flags & LLMHF_INJECTED) != 0;
        if (!shouldIgnoreHookEvent(injected)) {
            WPARAM param = wParam;
            if (wParam == WM_XBUTTONDOWN || wParam == WM_XBUTTONUP) {
                // En hook bas niveau, le bouton X est dans mouseData (pas dans wParam).
                param = MAKEWPARAM(0, HIWORD(ms->mouseData));
            }
            bool pressed = false;
            const dh::KeyId key = dh::mouseKeyFromHookMessage(static_cast<UINT>(wParam), param, pressed);
            if (key != 0) {
                // L'état « sur notre fenêtre » est évalué au moment du hook :
                // le clic qui ouvre une capture ne doit jamais servir de touche.
                // Seuls les appuis réels hors capture peuvent être ignorés ;
                // un relâchement passe toujours (voir isOwnUiMouseEvent).
                const bool overOwn = dh::isOwnUiMouseEvent(
                    pressed, g_app->capturing, injected, g_app->isPointOverOwnWindow(ms->pt));
                g_app->enqueueMouse(key, pressed, overOwn);
            }
        }
    }
    return CallNextHookEx(nullptr, nCode, wParam, lParam);
}

int mouseXFromLParam(LPARAM lp) {
    return static_cast<int>(static_cast<short>(LOWORD(lp)));
}

int mouseYFromLParam(LPARAM lp) {
    return static_cast<int>(static_cast<short>(HIWORD(lp)));
}

LRESULT CALLBACK windowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    App* app = g_app;
    switch (msg) {
    case WM_CREATE: {
        if (!app) {
            return -1;
        }
        app->hwnd = hwnd;

        HDC dc = GetDC(hwnd);
        app->dpi = dc ? GetDeviceCaps(dc, LOGPIXELSX) : 96;
        if (dc) {
            ReleaseDC(hwnd, dc);
        }
        if (app->dpi <= 0) {
            app->dpi = 96;
        }

        app->config = dh::loadConfigFile(app->configPath);
        app->engine.setConfig(app->config);
        app->syncActivity();
        app->createFonts();
        applyDarkTitleBar(hwnd);

        app->kbHook = SetWindowsHookExW(WH_KEYBOARD_LL, keyboardHookProc, GetModuleHandleW(nullptr), 0);
        if (!app->kbHook) {
            MessageBoxW(hwnd, L"Impossible d'installer le hook clavier.", L"DaHood Macro", MB_ICONERROR | MB_OK);
            app->destroyFonts();
            return -1;
        }
        app->mouseHook = SetWindowsHookExW(WH_MOUSE_LL, mouseHookProc, GetModuleHandleW(nullptr), 0);
        if (!app->mouseHook) {
            UnhookWindowsHookEx(app->kbHook);
            app->kbHook = nullptr;
            MessageBoxW(hwnd, L"Impossible d'installer le hook souris.", L"DaHood Macro", MB_ICONERROR | MB_OK);
            app->destroyFonts();
            return -1;
        }
        SetTimer(hwnd, kTimerId, 10, nullptr);
        return 0;
    }

    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        if (app && app->hwnd == hwnd) {
            app->paint(dc);
        }
        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_TIMER:
        if (app && wParam == kTimerId) {
            app->onTimer();
            return 0;
        }
        break;

    case WM_MOUSEMOVE:
        if (app) {
            app->onMouseMove(mouseXFromLParam(lParam), mouseYFromLParam(lParam));
        }
        return 0;

    case WM_MOUSELEAVE:
        if (app) {
            app->onMouseLeave();
        }
        return 0;

    case WM_SETCURSOR:
        if (app && LOWORD(lParam) == HTCLIENT) {
            app->updateCursor();
            return TRUE;
        }
        break;

    case WM_LBUTTONDOWN:
        SetFocus(hwnd);
        if (app) {
            app->onLeftDown(mouseXFromLParam(lParam), mouseYFromLParam(lParam));
        }
        return 0;

    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;

    case WM_ENDSESSION:
        if (app && wParam) {
            app->engine.releaseAll();
        }
        break;

    case WM_DESTROY:
        if (app) {
            KillTimer(hwnd, kTimerId);
            app->engine.releaseAll(); // toujours relâcher S/X avant de partir
            if (app->mouseHook) {
                UnhookWindowsHookEx(app->mouseHook);
                app->mouseHook = nullptr;
            }
            if (app->kbHook) {
                UnhookWindowsHookEx(app->kbHook);
                app->kbHook = nullptr;
            }
            app->destroyFonts();
            app->hwnd = nullptr;
        }
        PostQuitMessage(0);
        return 0;

    default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int) {
    SetProcessDPIAware();

    HANDLE mutex = CreateMutexW(nullptr, TRUE, kMutexName);
    if (mutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        MessageBoxW(nullptr, L"DaHood Macro est d\u00E9j\u00E0 lanc\u00E9.", L"DaHood Macro", MB_ICONINFORMATION | MB_OK);
        CloseHandle(mutex);
        return 0;
    }

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = windowProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = static_cast<HICON>(LoadImageW(hInstance, MAKEINTRESOURCEW(kAppIconId), IMAGE_ICON,
                                            GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON),
                                            LR_DEFAULTCOLOR));
    wc.hIconSm = static_cast<HICON>(LoadImageW(hInstance, MAKEINTRESOURCEW(kAppIconId), IMAGE_ICON,
                                               GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON),
                                               LR_DEFAULTCOLOR));
    if (!wc.hIcon) {
        wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    }
    if (!wc.hIconSm) {
        wc.hIconSm = wc.hIcon;
    }
    wc.lpszClassName = kWindowClass;
    if (!RegisterClassExW(&wc)) {
        MessageBoxW(nullptr, L"Impossible d'enregistrer la fen\u00EAtre.", L"DaHood Macro", MB_ICONERROR | MB_OK);
        if (mutex) {
            CloseHandle(mutex);
        }
        return 1;
    }

    App app;
    g_app = &app;

    wchar_t exePath[MAX_PATH] = {};
    const DWORD len = GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    std::error_code ec;
    std::filesystem::path dir = len > 0 ? std::filesystem::path(exePath).parent_path() : std::filesystem::path();
    if (dir.empty()) {
        dir = std::filesystem::current_path(ec);
    }
    app.configPath = dir / L"dahood_macro.ini";

    HDC screen = GetDC(nullptr);
    int dpi = screen ? GetDeviceCaps(screen, LOGPIXELSX) : 96;
    if (screen) {
        ReleaseDC(nullptr, screen);
    }
    if (dpi <= 0) {
        dpi = 96;
    }

    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT rc{0, 0, MulDiv(640, dpi, 96), MulDiv(620, dpi, 96)};
    AdjustWindowRectEx(&rc, style, FALSE, 0);
    const int winW = rc.right - rc.left;
    const int winH = rc.bottom - rc.top;

    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    int x = work.left + ((work.right - work.left) - winW) / 2;
    int y = work.top + ((work.bottom - work.top) - winH) / 2;
    if (x < work.left) x = work.left;
    if (y < work.top) y = work.top;

    HWND hwnd = CreateWindowExW(0, kWindowClass, L"DaHood Macro", style, x, y, winW, winH, nullptr, nullptr,
                                hInstance, nullptr);
    if (!hwnd) {
        // Le message d'erreur a déjà été affiché dans WM_CREATE.
        g_app = nullptr;
        if (mutex) {
            CloseHandle(mutex);
        }
        return 1;
    }
    app.hwnd = hwnd;

    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    g_app = nullptr;
    if (mutex) {
        CloseHandle(mutex);
    }
    return static_cast<int>(msg.wParam);
}
