#include <mod/amlmod.h>
#include <mod/logger.h>
#include <jni.h>
#include <time.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <dlfcn.h>

MYMOD(net.kennedy.fpshz, FPSHz, 0.4, Kennedy)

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

// Uso de CPU del juego (Android no deja leer el de todo el telefono)
static unsigned long long TicksJuego()
{
    FILE* f = fopen("/proc/self/stat", "r");
    if (!f) return 0;
    char b[512] = {0};
    fgets(b, sizeof(b), f);
    fclose(f);
    char* p = strrchr(b, ')');
    unsigned long u = 0, k = 0;
    if (p) sscanf(p + 2, "%*c %*d %*d %*d %*d %*d %*u %*u %*u %*u %*u %lu %lu", &u, &k);
    return (unsigned long long)u + k;
}

// RAM usada y total del telefono, en GB
static void LeerRam(float& usada, float& total)
{
    FILE* f = fopen("/proc/meminfo", "r");
    if (!f) return;
    char b[128];
    long t = 0, libre = 0;
    while (fgets(b, sizeof(b), f))
    {
        sscanf(b, "MemTotal: %ld", &t);
        sscanf(b, "MemAvailable: %ld", &libre);
    }
    fclose(f);
    total = t / 1048576.0f;
    usada = (t - libre) / 1048576.0f;
}

// Nombre del chip grafico
static const char* NombreGpu()
{
    typedef const unsigned char* (*GetString)(unsigned int);
    void* gl = dlopen("libGLESv2.so", RTLD_NOW);
    GetString get = gl ? (GetString)dlsym(gl, "glGetString") : nullptr;
    const unsigned char* n = get ? get(0x1F01) : nullptr; // GL_RENDERER
    return n ? (const char*)n : "?";
}

static void Linea(float y, const char* texto)
{
    unsigned short gxt[96];
    AsciiToGxtChar(texto, gxt);
    PrintString(30.0f, y, gxt);
}

DECL_HOOKv(Dibujo2D)
{
    Dibujo2D();

    static double inicio = Ahora();
    static int cuadros = 0, fps = 0;
    static int cpu = 0;
    static float ramUsada = 0, ramTotal = 0;
    static unsigned long long ticksAntes = TicksJuego();
    static char gpu[48] = "";
    if (!gpu[0]) snprintf(gpu, sizeof(gpu), "%s", NombreGpu());
    ++cuadros;
    double paso = Ahora() - inicio;
    if (paso >= 0.5)
    {
        fps = (int)(cuadros / paso + 0.5);
        cuadros = 0;
        unsigned long long ticks = TicksJuego();
        double seg = (ticks - ticksAntes) / (double)sysconf(_SC_CLK_TCK);
        cpu = (int)(100.0 * seg / (paso * sysconf(_SC_NPROCESSORS_CONF)) + 0.5);
        ticksAntes = ticks;
        LeerRam(ramUsada, ramTotal);
        inicio += paso;
    }

    char texto[64];
    if (hzMax >= 90) snprintf(texto, sizeof(texto), "%d FPS - %dHz Compatible", fps, hzMax);
    else if (hzMax > 0) snprintf(texto, sizeof(texto), "%d FPS - %dHz", fps, hzMax);
    else snprintf(texto, sizeof(texto), "%d FPS", fps);

    SetScale(1.0f);
    Color blanco = {255, 255, 255, 255};
    SetColor(&blanco);
    SetFontStyle(1);
    SetOrientation(1); // izquierda
    SetProportional(1);
    SetEdge(1);
    Linea(10.0f, texto);
    snprintf(texto, sizeof(texto), "CPU %d%%", cpu);
    Linea(35.0f, texto);
    snprintf(texto, sizeof(texto), "RAM %.1f/%.1f GB", ramUsada, ramTotal);
    Linea(60.0f, texto);
    snprintf(texto, sizeof(texto), "GPU %s", gpu);
    Linea(85.0f, texto);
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
