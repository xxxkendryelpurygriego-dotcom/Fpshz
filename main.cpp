#include <mod/amlmod.h>
#include <mod/logger.h>
#include <jni.h>
#include <time.h>
#include <stdio.h>

MYMOD(net.kennedy.fpshz, FPSHz, 0.3, Kennedy)

struct Color { unsigned char r, g, b, a; };

void (*AsciiToGxtChar)(const char*, unsigned short*);
void (*SetScale)(float);
void (*SetColor)(const Color*); // CRGBA se pasa por puntero
void (*SetFontStyle)(unsigned char);
void (*SetOrientation)(unsigned char);
void (*SetProportional)(unsigned char);
void (*SetEdge)(signed char);
void (*PrintString)(float, float, unsigned short*);
void (*RenderFontBuffer)();

static int hzMax = 0;

// Pregunta a Android cual es la tasa maxima de la pantalla
static int LeerHz()
{
    JNIEnv* env = aml->GetJNIEnvironment();
    jobject ctx = aml->GetAppContextObject();
    if (!env || !ctx) return 0;

    jclass cCtx = env->FindClass("android/content/Context");
    jmethodID getService = env->GetMethodID(cCtx, "getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;");
    jobject wm = env->CallObjectMethod(ctx, getService, env->NewStringUTF("window"));
    if (env->ExceptionCheck() || !wm) { env->ExceptionClear(); return 0; }

    jclass cWm = env->FindClass("android/view/WindowManager");
    jobject display = env->CallObjectMethod(wm, env->GetMethodID(cWm, "getDefaultDisplay", "()Landroid/view/Display;"));
    if (env->ExceptionCheck() || !display) { env->ExceptionClear(); return 0; }

    jclass cDisplay = env->FindClass("android/view/Display");
    jmethodID getModes = env->GetMethodID(cDisplay, "getSupportedModes", "()[Landroid/view/Display$Mode;");
    if (env->ExceptionCheck()) { env->ExceptionClear(); return 0; }
    jobjectArray modos = (jobjectArray)env->CallObjectMethod(display, getModes);
    if (env->ExceptionCheck() || !modos) { env->ExceptionClear(); return 0; }

    jclass cMode = env->FindClass("android/view/Display$Mode");
    jmethodID getRate = env->GetMethodID(cMode, "getRefreshRate", "()F");
    float mayor = 0.0f;
    for (int i = 0; i < env->GetArrayLength(modos); ++i)
    {
        jobject m = env->GetObjectArrayElement(modos, i);
        float r = env->CallFloatMethod(m, getRate);
        if (r > mayor) mayor = r;
        env->DeleteLocalRef(m);
    }
    return (int)(mayor + 0.5f);
}

static double Ahora()
{
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec / 1e9;
}

DECL_HOOKv(Dibujo2D)
{
    Dibujo2D();

    static double inicio = Ahora();
    static int cuadros = 0, fps = 0;
    ++cuadros;
    double paso = Ahora() - inicio;
    if (paso >= 0.5)
    {
        fps = (int)(cuadros / paso + 0.5);
        cuadros = 0;
        inicio += paso;
    }

    char texto[64];
    if (hzMax >= 90) snprintf(texto, sizeof(texto), "%d FPS - %dHz Compatible", fps, hzMax);
    else if (hzMax > 0) snprintf(texto, sizeof(texto), "%d FPS - %dHz", fps, hzMax);
    else snprintf(texto, sizeof(texto), "%d FPS", fps);

    unsigned short gxt[64];
    AsciiToGxtChar(texto, gxt);
    SetScale(1.0f);
    Color blanco = {255, 255, 255, 255};
    SetColor(&blanco);
    SetFontStyle(1);
    SetOrientation(1); // izquierda
    SetProportional(1);
    SetEdge(1);
    PrintString(30.0f, 10.0f, gxt);
    RenderFontBuffer();
}

#define BUSCAR(var, simbolo) \
    SET_TO(var, aml->GetSym(juego, simbolo)); \
    if (!var) { logger->Error("No encontre %s", simbolo); return; }

extern "C" void OnModLoad()
{
    logger->SetTag("FPSHz");
    void* juego = aml->GetLibHandle("libGTASA.so");
    if (!juego) return;

    BUSCAR(AsciiToGxtChar, "_Z14AsciiToGxtCharPKcPt");
    BUSCAR(SetScale, "_ZN5CFont8SetScaleEf");
    BUSCAR(SetColor, "_ZN5CFont8SetColorE5CRGBA");
    BUSCAR(SetFontStyle, "_ZN5CFont12SetFontStyleEh");
    BUSCAR(SetOrientation, "_ZN5CFont14SetOrientationEh");
    BUSCAR(SetProportional, "_ZN5CFont15SetProportionalEh");
    BUSCAR(SetEdge, "_ZN5CFont7SetEdgeEa");
    BUSCAR(PrintString, "_ZN5CFont11PrintStringEffPt");
    BUSCAR(RenderFontBuffer, "_ZN5CFont16RenderFontBufferEv");

    uintptr_t hud = aml->GetSym(juego, "_Z13Render2dStuffv");
    if (!hud) return;

    hzMax = LeerHz();
    HOOK(Dibujo2D, hud);
}
