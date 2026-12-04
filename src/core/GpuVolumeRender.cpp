#include "GpuVolumeRender.h"
#include <QCoreApplication>
#include <QGuiApplication>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLExtraFunctions>
#include <QOpenGLFramebufferObject>
#include <QOpenGLShaderProgram>
#include <QOpenGLVertexArrayObject>
#include <QThread>
#include <memory>

#ifndef GL_R16
#define GL_R16 0x822A
#endif
#ifndef GL_RGBA32F
#define GL_RGBA32F 0x8814
#endif
#ifndef GL_TEXTURE_3D
#define GL_TEXTURE_3D 0x806F
#endif
#ifndef GL_MAX_3D_TEXTURE_SIZE
#define GL_MAX_3D_TEXTURE_SIZE 0x8073
#endif
#ifndef GL_TEXTURE_WRAP_R
#define GL_TEXTURE_WRAP_R 0x8072
#endif

namespace {

const char* kVertex = R"(#version 330 core
void main() {
    // triângulo que cobre a tela inteira
    vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)";

// Mesma lógica de vr::render (VolumeRender.cpp): passos, tabela, iluminação e término antecipado
const char* kFragment = R"(#version 330 core
out vec4 frag;
uniform sampler3D vol;
uniform sampler2D lut;
uniform vec2 size;
uniform vec3 camCenter, camRight, camUp, camDir;
uniform float mmpp, farDist;
uniform vec3 boxLo, boxHi, gridLo, dims, volCenter;
uniform float spacing, stepMm;
uniform int mip, shade, clipOn;
uniform float clipDepth, vmin, vscale, mipLo, mipHi;

float sampleQ(vec3 g) {
    if (any(lessThan(g, vec3(0.0))) || any(greaterThan(g, dims - 1.0)))
        return -1.0;
    return texture(vol, (g + 0.5) / dims).r * 65535.0;
}
float rawAt(ivec3 p) { return texelFetch(vol, p, 0).r * 65535.0; }

void main() {
    vec2 pc = vec2(gl_FragCoord.x, size.y - gl_FragCoord.y);
    vec3 o = camCenter + camRight * ((pc.x - size.x * 0.5) * mmpp) - camUp * ((pc.y - size.y * 0.5) * mmpp)
             - camDir * farDist;
    vec3 d = camDir;
    d = mix(d, vec3(1e-9), lessThan(abs(d), vec3(1e-9)));
    vec3 ta = (boxLo - o) / d, tb = (boxHi - o) / d;
    vec3 tmin = min(ta, tb), tmax = max(ta, tb);
    float t0 = max(max(tmin.x, tmin.y), tmin.z), t1 = min(min(tmax.x, tmax.y), tmax.z);
    frag = vec4(0.0, 0.0, 0.0, 1.0);
    if (t1 <= t0)
        return;
    if (clipOn == 1) {
        float tc = dot(volCenter - o, camDir) + clipDepth;
        t0 = max(t0, tc);
        if (t0 >= t1)
            return;
    }
    vec3 g0 = (o + camDir * t0 - gridLo) / spacing;
    vec3 gd = camDir * (stepMm / spacing);
    int steps = int((t1 - t0) / stepMm) + 1;
    if (mip == 1) {
        float best = -1.0;
        for (int s = 0; s < steps; ++s)
            best = max(best, sampleQ(g0 + gd * float(s)));
        if (best < 0.0)
            return;
        float v = vmin + best * vscale;
        frag = vec4(vec3(clamp((v - mipLo) / (mipHi - mipLo), 0.0, 1.0)), 1.0);
        return;
    }
    vec3 c = vec3(0.0);
    float a = 0.0;
    ivec3 hiIdx = ivec3(dims) - 2;
    for (int s = 0; s < steps && a < 0.98; ++s) {
        vec3 g = g0 + gd * float(s);
        float q = sampleQ(g);
        if (q < 0.0)
            continue;
        vec4 e = texelFetch(lut, ivec2(min(4095, int(q) >> 4), 0), 0);
        if (e.a < 0.002)
            continue;
        float sh = 1.0, spec = 0.0;
        if (shade == 1) {
            ivec3 p = clamp(ivec3(g + 0.5), ivec3(1), hiIdx);
            vec3 grad = vec3(rawAt(p + ivec3(1, 0, 0)) - rawAt(p - ivec3(1, 0, 0)),
                             rawAt(p + ivec3(0, 1, 0)) - rawAt(p - ivec3(0, 1, 0)),
                             rawAt(p + ivec3(0, 0, 1)) - rawAt(p - ivec3(0, 0, 1)));
            float len = length(grad);
            if (len > 1e-3) {
                float dd = abs(dot(grad, -camDir)) / len;
                sh = 0.25 + 0.75 * dd;
                spec = 0.25 * pow(dd, 24.0);
            }
        }
        float w8 = (1.0 - a) * e.a;
        c += w8 * min(vec3(1.0), e.rgb * sh + spec);
        a += w8;
    }
    frag = vec4(min(c, vec3(1.0)), 1.0);
}
)";

struct State {
    bool tried = false, ok = false;
    QString renderer, error;
    std::unique_ptr<QOffscreenSurface> surface;
    std::unique_ptr<QOpenGLContext> ctx;
    std::unique_ptr<QOpenGLShaderProgram> prog;
    std::unique_ptr<QOpenGLVertexArrayObject> vao;
    std::unique_ptr<QOpenGLFramebufferObject> fbo;
    GLuint volTex = 0, lutTex = 0;
    const VolumeGrid* texGrid = nullptr;
    std::weak_ptr<const VolumeGrid> texWeak;
    GLint max3d = 0;
};

State& state()
{
    // Nunca destruído: o contexto OpenGL não pode ser apagado depois que o QGuiApplication encerra a plataforma
    static State* s = new State;
    return *s;
}

bool onGuiThread()
{
    return qobject_cast<QGuiApplication*>(QCoreApplication::instance()) &&
           QThread::currentThread() == QCoreApplication::instance()->thread();
}

bool init()
{
    State& s = state();
    if (s.tried)
        return s.ok;
    if (!onGuiThread())
        return false;
    s.tried = true;
    QSurfaceFormat fmt;
    fmt.setRenderableType(QSurfaceFormat::OpenGL);
    fmt.setVersion(3, 3);
    fmt.setProfile(QSurfaceFormat::CoreProfile);
    s.ctx = std::make_unique<QOpenGLContext>();
    s.ctx->setFormat(fmt);
    if (!s.ctx->create()) {
        s.error = QStringLiteral("OpenGL indisponível");
        return false;
    }
    if (s.ctx->isOpenGLES() || s.ctx->format().version() < qMakePair(3, 3)) {
        s.error = QStringLiteral("a placa de vídeo não oferece OpenGL 3.3 (versão %1.%2)")
                      .arg(s.ctx->format().majorVersion())
                      .arg(s.ctx->format().minorVersion());
        return false;
    }
    s.surface = std::make_unique<QOffscreenSurface>();
    s.surface->setFormat(s.ctx->format());
    s.surface->create();
    if (!s.surface->isValid() || !s.ctx->makeCurrent(s.surface.get())) {
        s.error = QStringLiteral("não foi possível ativar o OpenGL fora da tela");
        return false;
    }
    QOpenGLExtraFunctions* f = s.ctx->extraFunctions();
    s.renderer = QString::fromLatin1(reinterpret_cast<const char*>(f->glGetString(GL_RENDERER)));
    f->glGetIntegerv(GL_MAX_3D_TEXTURE_SIZE, &s.max3d);
    s.prog = std::make_unique<QOpenGLShaderProgram>();
    if (!s.prog->addShaderFromSourceCode(QOpenGLShader::Vertex, kVertex) ||
        !s.prog->addShaderFromSourceCode(QOpenGLShader::Fragment, kFragment) || !s.prog->link()) {
        s.error = QStringLiteral("falha ao compilar o shader: %1").arg(s.prog->log());
        s.ctx->doneCurrent();
        return false;
    }
    s.vao = std::make_unique<QOpenGLVertexArrayObject>();
    s.vao->create();
    f->glGenTextures(1, &s.lutTex);
    f->glBindTexture(GL_TEXTURE_2D, s.lutTex);
    f->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    f->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    s.ctx->doneCurrent();
    s.ok = true;
    return true;
}

bool uploadGrid(const GridPtr& grid)
{
    State& s = state();
    QOpenGLExtraFunctions* f = s.ctx->extraFunctions();
    if (s.volTex && s.texGrid == grid.get() && !s.texWeak.expired())
        return true;
    if (grid->nx > s.max3d || grid->ny > s.max3d || grid->nz > s.max3d) {
        s.error = QStringLiteral("volume maior que a textura 3D da placa (%1)").arg(s.max3d);
        return false;
    }
    if (!s.volTex)
        f->glGenTextures(1, &s.volTex);
    while (f->glGetError() != GL_NO_ERROR) {
    }
    f->glBindTexture(GL_TEXTURE_3D, s.volTex);
    f->glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    f->glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    f->glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    f->glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    f->glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    f->glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    f->glTexImage3D(GL_TEXTURE_3D, 0, GL_R16, grid->nx, grid->ny, grid->nz, 0, GL_RED, GL_UNSIGNED_SHORT,
                    grid->data.data());
    if (f->glGetError() != GL_NO_ERROR) {
        s.error = QStringLiteral("memória da placa de vídeo insuficiente para o volume");
        f->glDeleteTextures(1, &s.volTex);
        s.volTex = 0;
        s.texGrid = nullptr;
        return false;
    }
    s.texGrid = grid.get();
    s.texWeak = grid;
    return true;
}

} // namespace

bool vr::gpu::available()
{
    return init();
}

QString vr::gpu::rendererName()
{
    return init() ? state().renderer : QString();
}

QString vr::gpu::lastError()
{
    init();
    return state().error;
}

void vr::gpu::releaseGrid(const VolumeGrid* grid)
{
    State& s = state();
    if (!s.ok || !s.volTex || s.texGrid != grid || !onGuiThread())
        return;
    if (s.ctx->makeCurrent(s.surface.get())) {
        s.ctx->extraFunctions()->glDeleteTextures(1, &s.volTex);
        s.ctx->doneCurrent();
    }
    s.volTex = 0;
    s.texGrid = nullptr;
}

QImage vr::gpu::render(const GridPtr& grid, const Camera& cam, const Preset& preset, int width, int height,
                       const RenderOptions& opt)
{
    if (!grid || grid->data.empty() || width <= 0 || height <= 0 || !init() || !onGuiThread())
        return {};
    State& s = state();
    if (!s.ctx->makeCurrent(s.surface.get()))
        return {};
    struct Done {
        QOpenGLContext* c;
        ~Done() { c->doneCurrent(); }
    } done{s.ctx.get()};
    QOpenGLExtraFunctions* f = s.ctx->extraFunctions();
    if (!uploadGrid(grid))
        return {};
    if (!s.fbo || s.fbo->width() != width || s.fbo->height() != height) {
        s.fbo = std::make_unique<QOpenGLFramebufferObject>(width, height);
        if (!s.fbo->isValid()) {
            s.fbo.reset();
            s.error = QStringLiteral("framebuffer inválido");
            return {};
        }
    }
    const VolumeGrid& g = *grid;
    const double stepMm = g.spacing * 0.5;   // resolução cheia (sem a redução da CPU durante o arrasto)
    const std::vector<float> lut = vr::transferTable(preset, g, opt.shift, stepMm, opt.widthScale);
    f->glActiveTexture(GL_TEXTURE1);
    f->glBindTexture(GL_TEXTURE_2D, s.lutTex);
    f->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, 4096, 1, 0, GL_RGBA, GL_FLOAT, lut.data());
    f->glActiveTexture(GL_TEXTURE0);
    f->glBindTexture(GL_TEXTURE_3D, s.volTex);

    const Vec3 lo0 = g.boxMin(), ext = g.boxMax() - g.boxMin();
    auto frac = [](double v) { return std::clamp(v, 0.0, 1.0); };
    const Vec3 lo(lo0.x + ext.x * frac(opt.cropMin.x), lo0.y + ext.y * frac(opt.cropMin.y),
                  lo0.z + ext.z * frac(opt.cropMin.z));
    const Vec3 hi(lo0.x + ext.x * frac(opt.cropMax.x), lo0.y + ext.y * frac(opt.cropMax.y),
                  lo0.z + ext.z * frac(opt.cropMax.z));
    double mipLo = 0, mipHi = 1;
    vr::mipWindow(preset, g, opt.shift, &mipLo, &mipHi, opt.widthScale);
    // valores relativos ao centro do volume: precisão de float no shader com coordenadas grandes
    const Vec3 c0 = g.center();
    auto v3 = [](const Vec3& v) { return QVector3D(float(v.x), float(v.y), float(v.z)); };

    s.fbo->bind();
    f->glViewport(0, 0, width, height);
    f->glDisable(GL_DEPTH_TEST);
    f->glDisable(GL_BLEND);
    s.prog->bind();
    s.prog->setUniformValue("vol", 0);
    s.prog->setUniformValue("lut", 1);
    s.prog->setUniformValue("size", QVector2D(float(width), float(height)));
    s.prog->setUniformValue("camCenter", v3(cam.center - c0));
    s.prog->setUniformValue("camRight", v3(cam.right.normalized()));
    s.prog->setUniformValue("camUp", v3(cam.up.normalized()));
    s.prog->setUniformValue("camDir", v3(cam.dir()));
    s.prog->setUniformValue("mmpp", float(cam.mmPerPixel));
    s.prog->setUniformValue("farDist", float((hi - lo).length() * 2));
    s.prog->setUniformValue("boxLo", v3(lo - c0));
    s.prog->setUniformValue("boxHi", v3(hi - c0));
    s.prog->setUniformValue("gridLo", v3(lo0 - c0));
    s.prog->setUniformValue("volCenter", QVector3D(0, 0, 0));
    s.prog->setUniformValue("dims", QVector3D(float(g.nx), float(g.ny), float(g.nz)));
    s.prog->setUniformValue("spacing", float(g.spacing));
    s.prog->setUniformValue("stepMm", float(stepMm));
    s.prog->setUniformValue("mip", preset.mip ? 1 : 0);
    s.prog->setUniformValue("shade", preset.shade ? 1 : 0);
    s.prog->setUniformValue("clipOn", opt.clip ? 1 : 0);
    s.prog->setUniformValue("clipDepth", float(opt.clipDepth));
    s.prog->setUniformValue("vmin", float(g.vmin));
    s.prog->setUniformValue("vscale", float((g.vmax - g.vmin) / 65535.0));
    s.prog->setUniformValue("mipLo", float(mipLo));
    s.prog->setUniformValue("mipHi", float(mipHi));
    s.vao->bind();
    f->glDrawArrays(GL_TRIANGLES, 0, 3);
    s.vao->release();
    s.prog->release();
    f->glFinish();
    QImage img = s.fbo->toImage(true);
    s.fbo->release();
    return img.convertToFormat(QImage::Format_RGB32);
}
