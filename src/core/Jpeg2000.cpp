#include "Jpeg2000.h"

#include <QStringList>
#include <algorithm>
#include <cstring>

#include "dcmtk/dcmdata/dccodec.h"
#include "dcmtk/dcmdata/dcpixel.h"
#include "dcmtk/dcmdata/dcpixseq.h"
#include "dcmtk/dcmdata/dcpxitem.h"
#include <openjpeg.h>

namespace {

// JPEG 2000 Part 1 (sem perda, com perda), Part 2 multicomponente e HTJ2K
const char* const kSyntaxes[] = {"1.2.840.10008.1.2.4.90", "1.2.840.10008.1.2.4.91", "1.2.840.10008.1.2.4.92",
                                 "1.2.840.10008.1.2.4.93", "1.2.840.10008.1.2.4.201", "1.2.840.10008.1.2.4.202",
                                 "1.2.840.10008.1.2.4.203"};

struct MemStream {
    const uint8_t* data = nullptr;
    size_t size = 0, pos = 0;
    QByteArray* out = nullptr;   // escrita
};

OPJ_SIZE_T readFn(void* buf, OPJ_SIZE_T n, void* user)
{
    auto* m = static_cast<MemStream*>(user);
    if (m->pos >= m->size)
        return OPJ_SIZE_T(-1);
    n = std::min<OPJ_SIZE_T>(n, m->size - m->pos);
    std::memcpy(buf, m->data + m->pos, n);
    m->pos += n;
    return n;
}

OPJ_OFF_T skipFn(OPJ_OFF_T n, void* user)
{
    auto* m = static_cast<MemStream*>(user);
    const size_t limit = m->out ? size_t(m->out->size()) : m->size;
    if (n < 0) {
        const size_t back = std::min<size_t>(size_t(-n), m->pos);
        m->pos -= back;
        return -OPJ_OFF_T(back);
    }
    if (m->out) { // escrita: pular além do fim aumenta o buffer
        if (m->pos + size_t(n) > limit)
            m->out->resize(qsizetype(m->pos + size_t(n)));
        m->pos += size_t(n);
        return n;
    }
    const size_t fwd = std::min<size_t>(size_t(n), limit > m->pos ? limit - m->pos : 0);
    m->pos += fwd;
    return fwd ? OPJ_OFF_T(fwd) : OPJ_OFF_T(-1);
}

OPJ_BOOL seekFn(OPJ_OFF_T n, void* user)
{
    auto* m = static_cast<MemStream*>(user);
    if (n < 0)
        return OPJ_FALSE;
    if (m->out) {
        if (size_t(n) > size_t(m->out->size()))
            m->out->resize(qsizetype(n));
    } else if (size_t(n) > m->size) {
        return OPJ_FALSE;
    }
    m->pos = size_t(n);
    return OPJ_TRUE;
}

OPJ_SIZE_T writeFn(void* buf, OPJ_SIZE_T n, void* user)
{
    auto* m = static_cast<MemStream*>(user);
    if (m->pos + n > size_t(m->out->size()))
        m->out->resize(qsizetype(m->pos + n));
    std::memcpy(m->out->data() + m->pos, buf, n);
    m->pos += n;
    return n;
}

void errorFn(const char* msg, void* user)
{
    if (user)
        *static_cast<QString*>(user) += QString::fromLatin1(msg).trimmed() + QLatin1Char(' ');
}
void quietFn(const char*, void*) {}

} // namespace

bool j2k::isJpeg2000Syntax(const QString& uid)
{
    for (const char* s : kSyntaxes)
        if (uid == QLatin1String(s))
            return true;
    return false;
}

QStringList j2k::supportedSyntaxes()
{
    QStringList out;
    for (const char* s : kSyntaxes)
        if (DcmXfer(s).getXfer() != EXS_Unknown) // o DCMTK precisa saber ler o conjunto de dados
            out << QString::fromLatin1(s);
    return out;
}

bool j2k::decode(const QByteArray& stream, Frame& out, QString* error)
{
    auto fail = [error](const QString& e) {
        if (error)
            *error = e;
        return false;
    };
    if (stream.size() < 12)
        return fail(QStringLiteral("JPEG 2000: quadro vazio"));
    const auto* d = reinterpret_cast<const uint8_t*>(stream.constData());
    // JP2 (caixa de assinatura) ou codestream puro (marcador SOC FF4F)
    const bool jp2 = d[4] == 'j' && d[5] == 'P' && d[6] == ' ' && d[7] == ' ';
    MemStream m;
    m.data = d;
    m.size = size_t(stream.size());
    opj_stream_t* s = opj_stream_create(OPJ_J2K_STREAM_CHUNK_SIZE, OPJ_TRUE);
    opj_stream_set_user_data(s, &m, nullptr);
    opj_stream_set_user_data_length(s, m.size);
    opj_stream_set_read_function(s, readFn);
    opj_stream_set_skip_function(s, skipFn);
    opj_stream_set_seek_function(s, seekFn);
    opj_codec_t* c = opj_create_decompress(jp2 ? OPJ_CODEC_JP2 : OPJ_CODEC_J2K);
    QString msg;
    opj_set_error_handler(c, errorFn, &msg);
    opj_set_warning_handler(c, quietFn, nullptr);
    opj_set_info_handler(c, quietFn, nullptr);
    opj_dparameters_t p;
    opj_set_default_decoder_parameters(&p);
    opj_image_t* img = nullptr;
    bool ok = opj_setup_decoder(c, &p) && opj_read_header(s, c, &img) && opj_decode(c, s, img)
              && opj_end_decompress(c, s);
    if (ok && img && img->numcomps > 0) {
        const opj_image_comp_t& c0 = img->comps[0];
        out.width = int(c0.w);
        out.height = int(c0.h);
        out.components = int(std::min<OPJ_UINT32>(img->numcomps, 3));
        out.precision = int(c0.prec);
        out.isSigned = c0.sgnd != 0;
        for (int k = 1; k < out.components; ++k)
            if (img->comps[k].w != c0.w || img->comps[k].h != c0.h)
                ok = false, msg = QStringLiteral("componentes com subamostragem");
        if (ok) {
            const size_t n = size_t(out.width) * out.height;
            out.data.resize(n * size_t(out.components));
            for (int k = 0; k < out.components; ++k) {
                const OPJ_INT32* src = img->comps[k].data;
                for (size_t i = 0; i < n; ++i)
                    out.data[i * size_t(out.components) + size_t(k)] = src[i];
            }
        }
    } else {
        ok = false;
    }
    if (img)
        opj_image_destroy(img);
    opj_destroy_codec(c);
    opj_stream_destroy(s);
    if (!ok)
        return fail(QStringLiteral("JPEG 2000 inválido: %1").arg(msg.trimmed()));
    return true;
}

bool j2k::extractFrames(DcmDataset* ds, int numberOfFrames, std::vector<QByteArray>& frames, QString* error)
{
    frames.clear();
    auto fail = [error](const QString& e) {
        if (error)
            *error = e;
        return false;
    };
    DcmElement* el = nullptr;
    if (ds->findAndGetElement(DCM_PixelData, el).bad() || !el)
        return fail(QStringLiteral("Sem dados de pixel"));
    auto* pd = static_cast<DcmPixelData*>(el);
    DcmPixelSequence* seq = nullptr;
    if (pd->getEncapsulatedRepresentation(ds->getOriginalXfer(), nullptr, seq).bad() || !seq || seq->card() < 2)
        return fail(QStringLiteral("Pixel Data encapsulado não encontrado"));
    const Uint32 card = Uint32(seq->card());
    auto item = [seq](Uint32 i) {
        DcmPixelItem* it = nullptr;
        seq->getItem(it, i);
        Uint8* p = nullptr;
        if (!it || it->getUint8Array(p).bad() || !p)
            return QByteArray();
        return QByteArray(reinterpret_cast<const char*>(p), qsizetype(it->getLength()));
    };
    auto concat = [&](Uint32 from, Uint32 to) {
        QByteArray b;
        for (Uint32 i = from; i < to; ++i)
            b += item(i);
        return b;
    };
    const int n = std::max(1, numberOfFrames);
    if (n == 1) {
        frames.push_back(concat(1, card));
        return true;
    }
    if (card - 1 == Uint32(n)) { // um fragmento por quadro (o caso mais comum)
        for (Uint32 i = 1; i < card; ++i)
            frames.push_back(item(i));
        return true;
    }
    std::vector<Uint32> starts;
    for (int f = 0; f < n; ++f) {
        Uint32 start = 0;
        if (DcmCodec::determineStartFragment(Uint32(f), Sint32(n), seq, start).bad()) {
            starts.clear();
            break;
        }
        starts.push_back(start);
    }
    if (starts.empty()) {
        // Sem tabela de offsets: cada quadro começa num fragmento com o marcador SOC (FF 4F FF 51)
        for (Uint32 i = 1; i < card; ++i) {
            const QByteArray b = item(i);
            if (b.size() >= 4 && uint8_t(b[0]) == 0xFF && uint8_t(b[1]) == 0x4F && uint8_t(b[2]) == 0xFF
                && uint8_t(b[3]) == 0x51)
                starts.push_back(i);
        }
        if (int(starts.size()) != n)
            return fail(QStringLiteral("Não foi possível separar os quadros JPEG 2000"));
    }
    for (int f = 0; f < n; ++f)
        frames.push_back(concat(starts[size_t(f)], f + 1 < n ? starts[size_t(f) + 1] : card));
    return true;
}

QByteArray j2k::encodeLossless(const std::vector<int32_t>& samples, int width, int height, int components,
                               int precision, bool isSigned)
{
    std::vector<opj_image_cmptparm_t> cp(static_cast<size_t>(components));
    for (opj_image_cmptparm_t& c : cp) {
        std::memset(&c, 0, sizeof(c));
        c.dx = c.dy = 1;
        c.w = OPJ_UINT32(width);
        c.h = OPJ_UINT32(height);
        c.prec = OPJ_UINT32(precision);
        c.sgnd = isSigned ? 1 : 0;
    }
    opj_image_t* img = opj_image_create(OPJ_UINT32(components), cp.data(), components == 3 ? OPJ_CLRSPC_SRGB : OPJ_CLRSPC_GRAY);
    if (!img)
        return {};
    img->x1 = OPJ_UINT32(width);
    img->y1 = OPJ_UINT32(height);
    const size_t n = size_t(width) * height;
    for (int k = 0; k < components; ++k)
        for (size_t i = 0; i < n; ++i)
            img->comps[k].data[i] = samples[i * size_t(components) + size_t(k)];
    opj_cparameters_t p;
    opj_set_default_encoder_parameters(&p);
    p.tcp_numlayers = 1;
    p.tcp_rates[0] = 0;          // sem perda
    p.cp_disto_alloc = 1;
    p.irreversible = 0;
    p.tcp_mct = components == 3 ? 1 : 0;
    int res = 1;
    while (res < 6 && (1 << res) <= std::min(width, height))
        ++res;
    p.numresolution = res;
    QByteArray out;
    MemStream m;
    m.out = &out;
    opj_codec_t* c = opj_create_compress(OPJ_CODEC_J2K);
    opj_set_warning_handler(c, quietFn, nullptr);
    opj_set_info_handler(c, quietFn, nullptr);
    opj_stream_t* s = opj_stream_create(OPJ_J2K_STREAM_CHUNK_SIZE, OPJ_FALSE);
    opj_stream_set_user_data(s, &m, nullptr);
    opj_stream_set_write_function(s, writeFn);
    opj_stream_set_skip_function(s, skipFn);
    opj_stream_set_seek_function(s, seekFn);
    const bool ok = opj_setup_encoder(c, &p, img) && opj_start_compress(c, img, s) && opj_encode(c, s)
                    && opj_end_compress(c, s);
    opj_stream_destroy(s);
    opj_destroy_codec(c);
    opj_image_destroy(img);
    if (!ok)
        return {};
    if (out.size() % 2)
        out.append('\0'); // fragmentos DICOM têm tamanho par
    return out;
}
