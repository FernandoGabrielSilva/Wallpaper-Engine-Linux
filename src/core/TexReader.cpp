#include "core/TexReader.h"
#include <QFile>
#include <QtEndian>
#include <QColor>
#include <cstring>

#ifdef __has_include
#  if __has_include(<lz4.h>)
#    include <lz4.h>
#    define LWE_HAS_LZ4 1
#  endif
#endif

namespace lwe {

static quint32 readU32(const QByteArray& b, int off, bool* ok=nullptr) {
    if (off < 0 || off + 4 > b.size()) { if (ok) *ok = false; return 0; }
    if (ok) *ok = true;
    return qFromLittleEndian<quint32>(reinterpret_cast<const uchar*>(b.constData() + off));
}
static QByteArray readCStringBlock(const QByteArray& b, int& pos) {
    const int start = pos;
    while (pos < b.size() && b.at(pos) != '\0') ++pos;
    QByteArray s = b.mid(start, pos - start);
    if (pos < b.size()) ++pos;
    return s;
}

static QImage decodeDXT1(const QByteArray& data, int width, int height) {
    QImage img(width, height, QImage::Format_RGBA8888);
    img.fill(0);
    const int blocksX = (width + 3) / 4;
    const int blocksY = (height + 3) / 4;
    int p = 0;
    auto decode565 = [](quint16 c, int& r, int& g, int& bl) {
        r = ((c >> 11) & 0x1F) * 255 / 31;
        g = ((c >> 5) & 0x3F) * 255 / 63;
        bl = (c & 0x1F) * 255 / 31;
    };
    for (int by = 0; by < blocksY; ++by) {
        for (int bx = 0; bx < blocksX; ++bx) {
            if (p + 8 > data.size()) return img;
            const quint16 c0 = qFromLittleEndian<quint16>(reinterpret_cast<const uchar*>(data.constData() + p)); p += 2;
            const quint16 c1 = qFromLittleEndian<quint16>(reinterpret_cast<const uchar*>(data.constData() + p)); p += 2;
            const quint32 table = qFromLittleEndian<quint32>(reinterpret_cast<const uchar*>(data.constData() + p)); p += 4;
            int r[4], g[4], bl[4], a[4];
            decode565(c0, r[0], g[0], bl[0]); a[0]=255;
            decode565(c1, r[1], g[1], bl[1]); a[1]=255;
            if (c0 > c1) {
                r[2]=(2*r[0]+r[1])/3; g[2]=(2*g[0]+g[1])/3; bl[2]=(2*bl[0]+bl[1])/3; a[2]=255;
                r[3]=(r[0]+2*r[1])/3; g[3]=(g[0]+2*g[1])/3; bl[3]=(bl[0]+2*bl[1])/3; a[3]=255;
            } else {
                r[2]=(r[0]+r[1])/2; g[2]=(g[0]+g[1])/2; bl[2]=(bl[0]+bl[1])/2; a[2]=255;
                r[3]=0; g[3]=0; bl[3]=0; a[3]=0;
            }
            for (int py=0; py<4; ++py) {
                for (int px=0; px<4; ++px) {
                    const int idx = (table >> (2 * (4*py + px))) & 0x3;
                    const int x = bx*4+px;
                    const int y = by*4+py;
                    if (x >= width || y >= height) continue;
                    img.setPixelColor(x, y, QColor(r[idx], g[idx], bl[idx], a[idx]));
                }
            }
        }
    }
    return img;
}

static QImage decodeDXT5(const QByteArray& data, int width, int height) {
    QImage img(width, height, QImage::Format_RGBA8888);
    img.fill(0);
    const int blocksX = (width + 3) / 4;
    const int blocksY = (height + 3) / 4;
    int p = 0;
    auto decode565 = [](quint16 c, int& r, int& g, int& bl) {
        r = ((c >> 11) & 0x1F) * 255 / 31;
        g = ((c >> 5) & 0x3F) * 255 / 63;
        bl = (c & 0x1F) * 255 / 31;
    };
    for (int by = 0; by < blocksY; ++by) {
        for (int bx = 0; bx < blocksX; ++bx) {
            if (p + 16 > data.size()) return img;
            const quint8 a0 = static_cast<quint8>(data.at(p));
            const quint8 a1 = static_cast<quint8>(data.at(p+1));
            quint64 alphaBits = 0;
            for (int i=0;i<6;i++) alphaBits |= (quint64(static_cast<quint8>(data.at(p+2+i))) << (8*i));
            p += 8;
            quint8 alpha[8];
            alpha[0]=a0; alpha[1]=a1;
            if (a0 > a1) { for (int i=2;i<8;i++) alpha[i] = quint8(((8-i)*a0 + (i-1)*a1) / 7); }
            else { for (int i=2;i<6;i++) alpha[i] = quint8(((6-i)*a0 + (i-1)*a1) / 5); alpha[6]=0; alpha[7]=255; }

            const quint16 c0 = qFromLittleEndian<quint16>(reinterpret_cast<const uchar*>(data.constData() + p)); p += 2;
            const quint16 c1 = qFromLittleEndian<quint16>(reinterpret_cast<const uchar*>(data.constData() + p)); p += 2;
            const quint32 table = qFromLittleEndian<quint32>(reinterpret_cast<const uchar*>(data.constData() + p)); p += 4;
            int r[4], g[4], bl[4];
            decode565(c0,r[0],g[0],bl[0]); decode565(c1,r[1],g[1],bl[1]);
            r[2]=(2*r[0]+r[1])/3; g[2]=(2*g[0]+g[1])/3; bl[2]=(2*bl[0]+bl[1])/3;
            r[3]=(r[0]+2*r[1])/3; g[3]=(g[0]+2*g[1])/3; bl[3]=(bl[0]+2*bl[1])/3;
            for (int py=0; py<4; ++py) {
                for (int px=0; px<4; ++px) {
                    const int pix = 4*py+px;
                    const int colorIdx = (table >> (2 * pix)) & 0x3;
                    const int aIdx = int((alphaBits >> (3*pix)) & 0x7);
                    const int x = bx*4+px;
                    const int y = by*4+py;
                    if (x >= width || y >= height) continue;
                    img.setPixelColor(x, y, QColor(r[colorIdx], g[colorIdx], bl[colorIdx], alpha[aIdx]));
                }
            }
        }
    }
    return img;
}

static QImage decodeRGBA8(const QByteArray& data, int width, int height) {
    const qint64 need = qint64(width) * qint64(height) * 4;
    if (data.size() < need) return {};
    QImage img(reinterpret_cast<const uchar*>(data.constData()), width, height, width*4, QImage::Format_RGBA8888);
    return img.copy();
}

bool TexReader::load(const QString& path, QString* error) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error) *error = QStringLiteral("cannot open tex: ") + f.errorString();
        return false;
    }
    return loadFromData(f.readAll(), error);
}

bool TexReader::loadFromData(const QByteArray& data, QString* error) {
    m_image = {};
    m_formatName.clear();
    if (data.size() < 16) { if (error) *error = "tex too small"; return false; }

    // Embedded container shortcut.
    const int pngPos = data.indexOf(QByteArray::fromHex("89504e470d0a1a0a"));
    if (pngPos >= 0) { QImage img; if (img.loadFromData(data.mid(pngPos))) { m_image=img; m_formatName="embedded-png"; return true; } }
    const int jpgPos = data.indexOf(QByteArray::fromHex("ffd8ff"));
    if (jpgPos >= 0) { QImage img; if (img.loadFromData(data.mid(jpgPos))) { m_image=img; m_formatName="embedded-jpeg"; return true; } }
    const int gifPos = data.indexOf("GIF8");
    if (gifPos >= 0) { QImage img; if (img.loadFromData(data.mid(gifPos))) { m_image=img; m_formatName="embedded-gif"; return true; } }

    int pos = 0;
    const QByteArray magic = readCStringBlock(data, pos);
    if (!magic.startsWith("TEXV")) { if (error) *error = "not a TEX file"; return false; }

    int width = 0;
    int height = 0;
    quint32 texFormat = 0;

    // TEXI0001
    if (data.mid(pos, 8).startsWith("TEXI")) {
        readCStringBlock(data, pos); // TEXI0001
        bool ok=false;
        (void)readU32(data,pos,&ok); pos+=4; // unk
        (void)readU32(data,pos,&ok); pos+=4; // flags
        width = int(readU32(data,pos,&ok)); pos+=4;
        height = int(readU32(data,pos,&ok)); pos+=4;
        (void)readU32(data,pos,&ok); pos+=4; // img_width
        (void)readU32(data,pos,&ok); pos+=4; // img_height
        texFormat = readU32(data,pos,&ok); pos+=4;
        if (!ok || width <= 0 || height <= 0 || width > 32768 || height > 32768) {
            if (error) *error = "invalid TEX dimensions"; return false;
        }
    }

    const int texbPos = data.indexOf("TEXB", pos);
    if (texbPos < 0) { if (error) *error = "TEXB container not found"; return false; }
    pos = texbPos;
    const QByteArray texb = readCStringBlock(data, pos);
    Q_UNUSED(texb);

    bool ok=false;
    const quint32 imageCount = readU32(data,pos,&ok); pos+=4;
    (void)imageCount;
    // Common TEXB0003/0004 observed: then u32 unk, u32 unk, u32 mipCount, width, height, isCompressed, decompressedSize, compressedSize, data...
    // But layout varies. Try to read this shape.
    const quint32 unkA = readU32(data,pos,&ok); pos+=4;
    const quint32 unkB = readU32(data,pos,&ok); pos+=4;
    const quint32 mipCount = readU32(data,pos,&ok); pos+=4;
    Q_UNUSED(unkA); Q_UNUSED(unkB);
    if (!ok || mipCount == 0 || mipCount > 32) {
        if (error) *error = "unsupported TEXB layout"; return false;
    }

    // Read first mip level.
    const quint32 mipW = readU32(data,pos,&ok); pos+=4;
    const quint32 mipH = readU32(data,pos,&ok); pos+=4;
    const quint32 isCompressed = readU32(data,pos,&ok); pos+=4;
    const quint32 decompSize = readU32(data,pos,&ok); pos+=4;
    const quint32 compSize = readU32(data,pos,&ok); pos+=4;
    if (!ok) { if (error) *error = "truncated TEXB mip header"; return false; }
    if (mipW == 0 || mipH == 0 || mipW > 32768 || mipH > 32768) { if (error) *error = "invalid mip dimensions"; return false; }
    if (pos + int(compSize) > data.size()) { if (error) *error = "truncated TEXB mip data"; return false; }

    QByteArray payload = data.mid(pos, int(compSize));
    QByteArray decompressed;
    if (isCompressed == 1) {
#ifdef LWE_HAS_LZ4
        decompressed.resize(int(decompSize));
        const int n = LZ4_decompress_safe(payload.constData(), decompressed.data(), payload.size(), decompressed.size());
        if (n < 0 || n != int(decompSize)) { if (error) *error = "LZ4 decompression failed"; return false; }
#else
        if (error) *error = "LZ4 support not available";
        return false;
#endif
    } else {
        decompressed = payload;
    }

    const qint64 pixelCount = qint64(mipW) * qint64(mipH);
    if (decompressed.size() == pixelCount * 4) {
        m_image = decodeRGBA8(decompressed, int(mipW), int(mipH));
        m_formatName = QStringLiteral("rgba8");
    } else if (decompressed.size() == ((int(mipW)+3)/4) * ((int(mipH)+3)/4) * 8) {
        // Could be DXT1 or DXT5? DXT1 is 8 bytes/block, DXT5 is 16.
        m_image = decodeDXT1(decompressed, int(mipW), int(mipH));
        m_formatName = QStringLiteral("dxt1");
    } else if (decompressed.size() == ((int(mipW)+3)/4) * ((int(mipH)+3)/4) * 16) {
        m_image = decodeDXT5(decompressed, int(mipW), int(mipH));
        m_formatName = QStringLiteral("dxt5");
    } else {
        // Some formats store RGBA8; others not supported yet.
        if (error) *error = QStringLiteral("unsupported TEX pixel format (decompressed=%1, %2x%3, fmt=%4)")
                               .arg(decompressed.size()).arg(mipW).arg(mipH).arg(texFormat);
        return false;
    }

    if (m_image.isNull()) { if (error) *error = "failed to decode TEX image"; return false; }
    return true;
}

} // namespace lwe
