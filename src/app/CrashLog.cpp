#include "CrashLog.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <atomic>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <dbghelp.h>
#endif

namespace logging {

namespace {
char g_crashPath[1024] = {0};
char g_logPath[1024] = {0};
std::atomic<const char*> g_step{"início"};
std::atomic<bool> g_inCrash{false};

void appendLog(const char* text)
{
    if (!g_logPath[0])
        return;
    if (FILE* f = std::fopen(g_logPath, "a")) {
        std::fputs(text, f);
        std::fclose(f);
    }
}

void messageHandler(QtMsgType type, const QMessageLogContext& ctx, const QString& msg)
{
    static const char* names[] = {"DEBUG", "AVISO", "ERRO", "FATAL", "INFO"};
    const char* name = int(type) >= 0 && int(type) < 5 ? names[int(type)] : "?";
    const QByteArray line = QStringLiteral("%1 [%2] %3%4\n")
                                .arg(QDateTime::currentDateTime().toString(QStringLiteral("dd/MM/yyyy HH:mm:ss")),
                                     QString::fromLatin1(name), msg,
                                     ctx.file ? QStringLiteral(" (%1:%2)").arg(QString::fromUtf8(ctx.file)).arg(ctx.line)
                                              : QString())
                                .toUtf8();
    if (type != QtDebugMsg)
        appendLog(line.constData());
    std::fputs(line.constData(), stderr);
    if (type == QtFatalMsg) {
        if (FILE* f = std::fopen(g_crashPath, "a")) {
            std::fprintf(f, "Erro fatal do Qt na etapa \"%s\": %s\n", g_step.load(), line.constData());
            std::fclose(f);
        }
    }
}

void writeHeader(FILE* f, const char* reason)
{
    std::fprintf(f, "Natila Dicom Viewer %s travou.\nMotivo: %s\nEtapa: %s\n",
                 QCoreApplication::applicationVersion().toUtf8().constData(), reason, g_step.load());
}

#ifdef _WIN32
void writeStack(FILE* f, CONTEXT* ctxIn)
{
    HANDLE proc = GetCurrentProcess(), thread = GetCurrentThread();
    SymSetOptions(SYMOPT_LOAD_LINES | SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS);
    SymInitialize(proc, nullptr, TRUE);
    CONTEXT ctx;
    if (ctxIn)
        ctx = *ctxIn;
    else
        RtlCaptureContext(&ctx);
    STACKFRAME64 frame = {};
    frame.AddrPC.Offset = ctx.Rip;
    frame.AddrFrame.Offset = ctx.Rbp;
    frame.AddrStack.Offset = ctx.Rsp;
    frame.AddrPC.Mode = frame.AddrFrame.Mode = frame.AddrStack.Mode = AddrModeFlat;
    std::fprintf(f, "Pilha:\n");
    for (int i = 0; i < 48; ++i) {
        if (!StackWalk64(IMAGE_FILE_MACHINE_AMD64, proc, thread, &frame, &ctx, nullptr, SymFunctionTableAccess64,
                         SymGetModuleBase64, nullptr) ||
            frame.AddrPC.Offset == 0)
            break;
        const DWORD64 addr = frame.AddrPC.Offset;
        char modName[MAX_PATH] = "?";
        const DWORD64 base = SymGetModuleBase64(proc, addr);
        if (base)
            GetModuleFileNameA(HMODULE(base), modName, MAX_PATH);
        const char* shortMod = std::strrchr(modName, '\\') ? std::strrchr(modName, '\\') + 1 : modName;
        alignas(SYMBOL_INFO) char buf[sizeof(SYMBOL_INFO) + 512];
        auto* sym = reinterpret_cast<SYMBOL_INFO*>(buf);
        sym->SizeOfStruct = sizeof(SYMBOL_INFO);
        sym->MaxNameLen = 511;
        DWORD64 disp = 0;
        IMAGEHLP_LINE64 line = {};
        line.SizeOfStruct = sizeof(line);
        DWORD lineDisp = 0;
        const bool hasSym = SymFromAddr(proc, addr, &disp, sym);
        const bool hasLine = SymGetLineFromAddr64(proc, addr, &lineDisp, &line);
        std::fprintf(f, "  %2d %s+0x%llx %s", i, shortMod, (unsigned long long)(addr - base), hasSym ? sym->Name : "");
        if (hasLine)
            std::fprintf(f, " (%s:%lu)", line.FileName, line.LineNumber);
        std::fprintf(f, "\n");
    }
    SymCleanup(proc);
}

void report(const char* reason, CONTEXT* ctx)
{
    if (g_inCrash.exchange(true))
        return;
    if (FILE* f = std::fopen(g_crashPath, "w")) {
        writeHeader(f, reason);
        writeStack(f, ctx);
        std::fclose(f);
    }
    wchar_t msg[1400];
    swprintf(msg, 1400,
             L"O Natila Dicom Viewer encontrou um erro e precisa fechar.\n\nEtapa: %hs\nMotivo: %hs\n\n"
             L"Os detalhes foram gravados em:\n%hs\n\nEnvie esse arquivo para o suporte.",
             g_step.load(), reason, g_crashPath);
    if (!qEnvironmentVariableIsSet("LAUDO_SEM_AVISO"))
        MessageBoxW(nullptr, msg, L"Natila Dicom Viewer", MB_OK | MB_ICONERROR);
}

LONG WINAPI sehFilter(EXCEPTION_POINTERS* ep)
{
    char reason[128];
    std::snprintf(reason, sizeof reason, "exceção 0x%08lX no endereço %p",
                  ep->ExceptionRecord->ExceptionCode, ep->ExceptionRecord->ExceptionAddress);
    report(reason, ep->ContextRecord);
    return EXCEPTION_EXECUTE_HANDLER;
}
#else
void report(const char* reason, void*)
{
    if (g_inCrash.exchange(true))
        return;
    if (FILE* f = std::fopen(g_crashPath, "w")) {
        writeHeader(f, reason);
        std::fclose(f);
    }
}
#endif

void onTerminate()
{
    const char* what = "std::terminate";
    static char buf[300];
    if (auto e = std::current_exception()) {
        try {
            std::rethrow_exception(e);
        } catch (const std::exception& ex) {
            std::snprintf(buf, sizeof buf, "exceção C++ não tratada: %s", ex.what());
            what = buf;
        } catch (...) {
            what = "exceção C++ não tratada";
        }
    }
    report(what, nullptr);
    std::_Exit(3);
}

void onAbort(int)
{
    report("abort()", nullptr);
    std::_Exit(3);
}
} // namespace

namespace {
bool g_prevFailed = false;
QString markerPath()
{
    return QDir(folder()).filePath(QStringLiteral("abrindo.marca"));
}
} // namespace

bool previousStartFailed()
{
    return g_prevFailed;
}

void startupFinished()
{
    QFile::remove(markerPath());
}

QString folder()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
}

QString crashFile()
{
    return QString::fromLocal8Bit(g_crashPath);
}

void step(const char* what)
{
    g_step = what;
}

void install()
{
    const QString dir = folder();
    QDir().mkpath(dir);
    const QByteArray crash = QDir::toNativeSeparators(QDir(dir).filePath(QStringLiteral("erro.txt"))).toLocal8Bit();
    const QByteArray log = QDir::toNativeSeparators(QDir(dir).filePath(QStringLiteral("log.txt"))).toLocal8Bit();
    std::snprintf(g_crashPath, sizeof g_crashPath, "%s", crash.constData());
    std::snprintf(g_logPath, sizeof g_logPath, "%s", log.constData());
    // log.txt não cresce sem limite
    if (FILE* f = std::fopen(g_logPath, "rb")) {
        std::fseek(f, 0, SEEK_END);
        const long size = std::ftell(f);
        std::fclose(f);
        if (size > 1024 * 1024)
            std::remove(g_logPath);
    }
    g_prevFailed = QFile::exists(markerPath());
    {
        QFile m(markerPath());
        if (m.open(QIODevice::WriteOnly))
            m.write("1");
    }
    qInstallMessageHandler(messageHandler);
    std::set_terminate(onTerminate);
    std::signal(SIGABRT, onAbort);
#ifdef _WIN32
    SetUnhandledExceptionFilter(sehFilter);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#endif
    appendLog(QStringLiteral("---- %1 Natila Dicom Viewer %2 iniciado\n")
                  .arg(QDateTime::currentDateTime().toString(QStringLiteral("dd/MM/yyyy HH:mm:ss")),
                       QCoreApplication::applicationVersion())
                  .toUtf8()
                  .constData());
}

} // namespace logging
