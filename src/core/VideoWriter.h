#pragma once
#include <QImage>
#include <QSize>
#include <QString>
#include <memory>

// Gravação de vídeo a partir de imagens (cine de uma série, rotação do 3D):
// - MP4 (H.264): no Windows pelo Media Foundation do próprio sistema; nos outros, pelo ffmpeg instalado;
// - GIF animado (paleta com 232 tons de cinza + 24 cores para as anotações), sem dependências;
// - AVI com quadros JPEG (Motion JPEG), sem dependências.
namespace video {

enum class Format { Mp4, Gif, Avi };

QString extension(Format f);     // "mp4", "gif", "avi"
QString formatName(Format f);    // "MP4 (H.264)"...
Format formatForPath(const QString& path, Format fallback = Format::Mp4);
bool mp4Available();             // Windows: sim; outros: ffmpeg no PATH

class Writer {
public:
    Writer();
    ~Writer();
    Writer(const Writer&) = delete;
    Writer& operator=(const Writer&) = delete;

    // size: tamanho do vídeo (no MP4 arredondado para números pares); fps: quadros por segundo
    bool open(const QString& path, Format format, QSize size, double fps, QString* error = nullptr);
    // Quadro de qualquer tamanho: reduzido/ampliado mantendo a proporção, com faixas pretas
    bool addFrame(const QImage& frame);
    bool close(QString* error = nullptr);
    bool isOpen() const;
    int frameCount() const;
    QSize size() const;

    struct Backend;

private:
    std::unique_ptr<Backend> m_backend;
    QSize m_size;
    int m_frames = 0;
    QString m_error;
};

} // namespace video
