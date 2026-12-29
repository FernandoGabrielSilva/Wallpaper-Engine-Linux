#include "TexDecoder.h"
#include <QColor>
#include <QFile>
#include <QtEndian>
#include <cstring>
#ifdef __has_include
#  if __has_include(<lz4.h>)
#    include <lz4.h>
#    define LWE_HAS_LZ4 1
#  endif
#endif

namespace lwe {

static quint32 u32(const QByteArray& b, int off, bool* ok=nullptr){ if(off<0||off+4>b.size()){if(ok)*ok=false;return 0;} if(ok)*ok=true; return qFromLittleEndian<quint32>(reinterpret_cast<const uchar*>(b.constData()+off)); }
static QByteArray cstr(const QByteArray& b, int& pos){ int s=pos; while(pos<b.size() && b.at(pos)!='\0') ++pos; QByteArray r=b.mid(s,pos-s); if(pos<b.size()) ++pos; return r; }

static QImage decodeDXT1(const QByteArray& data, int width, int height) {
    QImage img(width, height, QImage::Format_RGBA8888); img.fill(0);
    const int bxN=(width+3)/4, byN=(height+3)/4; int p=0;
    auto d565=[](quint16 c,int&r,int&g,int&bl){ r=((c>>11)&31)*255/31; g=((c>>5)&63)*255/63; bl=(c&31)*255/31; };
    for(int by=0; by<byN; ++by) for(int bx=0; bx<bxN; ++bx){ if(p+8>data.size()) return img;
        quint16 c0=qFromLittleEndian<quint16>(reinterpret_cast<const uchar*>(data.constData()+p)); p+=2;
        quint16 c1=qFromLittleEndian<quint16>(reinterpret_cast<const uchar*>(data.constData()+p)); p+=2;
        quint32 table=qFromLittleEndian<quint32>(reinterpret_cast<const uchar*>(data.constData()+p)); p+=4;
        int r[4],g[4],bl[4],a[4]; d565(c0,r[0],g[0],bl[0]); a[0]=255; d565(c1,r[1],g[1],bl[1]); a[1]=255;
        if(c0>c1){ r[2]=(2*r[0]+r[1])/3; g[2]=(2*g[0]+g[1])/3; bl[2]=(2*bl[0]+bl[1])/3; a[2]=255; r[3]=(r[0]+2*r[1])/3; g[3]=(g[0]+2*g[1])/3; bl[3]=(bl[0]+2*bl[1])/3; a[3]=255; }
        else { r[2]=(r[0]+r[1])/2; g[2]=(g[0]+g[1])/2; bl[2]=(bl[0]+bl[1])/2; a[2]=255; r[3]=g[3]=bl[3]=0; a[3]=0; }
        for(int py=0;py<4;++py) for(int px=0;px<4;++px){ int idx=(table>>(2*(4*py+px)))&3; int x=bx*4+px,y=by*4+py; if(x<width&&y<height) img.setPixelColor(x,y,QColor(r[idx],g[idx],bl[idx],a[idx])); }
    }
    return img;
}

static QImage decodeDXT5(const QByteArray& data, int width, int height) {
    QImage img(width, height, QImage::Format_RGBA8888); img.fill(0);
    const int bxN=(width+3)/4, byN=(height+3)/4; int p=0;
    auto d565=[](quint16 c,int&r,int&g,int&bl){ r=((c>>11)&31)*255/31; g=((c>>5)&63)*255/63; bl=(c&31)*255/31; };
    for(int by=0; by<byN; ++by) for(int bx=0; bx<bxN; ++bx){ if(p+16>data.size()) return img;
        quint8 a0=quint8(data[p]), a1=quint8(data[p+1]); quint64 ab=0; for(int i=0;i<6;i++) ab|=(quint64(quint8(data[p+2+i]))<<(8*i)); p+=8;
        quint8 alpha[8]; alpha[0]=a0; alpha[1]=a1; if(a0>a1){ for(int i=2;i<8;i++) alpha[i]=quint8(((8-i)*a0 + (i-1)*a1)/7); } else { for(int i=2;i<6;i++) alpha[i]=quint8(((6-i)*a0 + (i-1)*a1)/5); alpha[6]=0; alpha[7]=255; }
        quint16 c0=qFromLittleEndian<quint16>(reinterpret_cast<const uchar*>(data.constData()+p)); p+=2;
        quint16 c1=qFromLittleEndian<quint16>(reinterpret_cast<const uchar*>(data.constData()+p)); p+=2;
        quint32 table=qFromLittleEndian<quint32>(reinterpret_cast<const uchar*>(data.constData()+p)); p+=4;
        int r[4],g[4],bl[4]; d565(c0,r[0],g[0],bl[0]); d565(c1,r[1],g[1],bl[1]); r[2]=(2*r[0]+r[1])/3; g[2]=(2*g[0]+g[1])/3; bl[2]=(2*bl[0]+bl[1])/3; r[3]=(r[0]+2*r[1])/3; g[3]=(g[0]+2*g[1])/3; bl[3]=(bl[0]+2*bl[1])/3;
        for(int py=0;py<4;++py) for(int px=0;px<4;++px){ int pix=4*py+px; int cidx=(table>>(2*pix))&3; int aidx=int((ab>>(3*pix))&7); int x=bx*4+px,y=by*4+py; if(x<width&&y<height) img.setPixelColor(x,y,QColor(r[cidx],g[cidx],bl[cidx],alpha[aidx])); }
    }
    return img;
}

static QImage decodeBC2(const QByteArray& data, int width, int height) {
    QImage img(width, height, QImage::Format_RGBA8888); img.fill(0);
    const int bxN=(width+3)/4, byN=(height+3)/4; int p=0;
    auto d565=[](quint16 c,int&r,int&g,int&bl){ r=((c>>11)&31)*255/31; g=((c>>5)&63)*255/63; bl=(c&31)*255/31; };
    for(int by=0; by<byN; ++by) for(int bx=0; bx<bxN; ++bx){ if(p+16>data.size()) return img;
        quint8 alphaNib[16];
        for(int i=0;i<8;i++){ quint8 byte=quint8(data[p+i]); alphaNib[i*2]= (byte & 0x0F) * 17; alphaNib[i*2+1]= ((byte>>4)&0x0F) * 17; }
        p+=8;
        quint16 c0=qFromLittleEndian<quint16>(reinterpret_cast<const uchar*>(data.constData()+p)); p+=2;
        quint16 c1=qFromLittleEndian<quint16>(reinterpret_cast<const uchar*>(data.constData()+p)); p+=2;
        quint32 table=qFromLittleEndian<quint32>(reinterpret_cast<const uchar*>(data.constData()+p)); p+=4;
        int r[4],g[4],bl[4]; d565(c0,r[0],g[0],bl[0]); d565(c1,r[1],g[1],bl[1]); r[2]=(2*r[0]+r[1])/3; g[2]=(2*g[0]+g[1])/3; bl[2]=(2*bl[0]+bl[1])/3; r[3]=(r[0]+2*r[1])/3; g[3]=(g[0]+2*g[1])/3; bl[3]=(bl[0]+2*bl[1])/3;
        for(int py=0;py<4;++py) for(int px=0;px<4;++px){ int pix=4*py+px; int cidx=(table>>(2*pix))&3; int x=bx*4+px,y=by*4+py; if(x<width&&y<height) img.setPixelColor(x,y,QColor(r[cidx],g[cidx],bl[cidx],alphaNib[pix])); }
    }
    return img;
}

static QImage decodeRGBA8(const QByteArray& data, int width, int height) {
    const qint64 need = qint64(width)*height*4; if(data.size() < need) return {};
    QImage img(reinterpret_cast<const uchar*>(data.constData()), width, height, width*4, QImage::Format_RGBA8888); return img.copy();
}
static QImage decodeRG8(const QByteArray& data, int width, int height) {
    const qint64 need = qint64(width)*height*2; if(data.size() < need) return {};
    QImage img(width,height,QImage::Format_RGBA8888);
    for(int y=0;y<height;++y) for(int x=0;x<width;++x){ int i=(y*width+x)*2; quint8 r=quint8(data[i]); quint8 g=quint8(data[i+1]); img.setPixelColor(x,y,QColor(r,g,0,255)); }
    return img;
}
static QImage decodeR8(const QByteArray& data, int width, int height) {
    const qint64 need = qint64(width)*height; if(data.size() < need) return {};
    QImage img(width,height,QImage::Format_RGBA8888);
    for(int y=0;y<height;++y) for(int x=0;x<width;++x){ quint8 v=quint8(data[y*width+x]); img.setPixelColor(x,y,QColor(v,v,v,255)); }
    return img;
}

TexDecodeResult TexDecoder::decodeFile(const QString& path, int imageIndex) {
    QFile f(path);
    if(!f.open(QIODevice::ReadOnly)) return {false,false,{},{},{},"cannot open tex: " + f.errorString(),0,0,0};
    return decode(f.readAll(), imageIndex);
}

TexDecodeResult TexDecoder::decode(const QByteArray& data, int imageIndex) {
    TexDecodeResult res;
    if (data.size() < 16) { res.error = "tex too small"; return res; }

    // MP4 embedded
    if (data.indexOf("ftyp") >= 0 && data.indexOf("ftyp") < 64) {
        res.ok = true; res.isVideo = true; res.videoBytes = data; res.error.clear(); return res;
    }
    // Embedded images
    const int pngPos = data.indexOf(QByteArray::fromHex("89504e470d0a1a0a"));
    if (pngPos >= 0) { QImage img; if (img.loadFromData(data.mid(pngPos))) { res.ok=true; res.image=img; res.width=img.width(); res.height=img.height(); return res; } }
    const int jpgPos = data.indexOf(QByteArray::fromHex("ffd8ff"));
    if (jpgPos >= 0) { QImage img; if (img.loadFromData(data.mid(jpgPos))) { res.ok=true; res.image=img; res.width=img.width(); res.height=img.height(); return res; } }
    const int gifPos = data.indexOf("GIF8");
    if (gifPos >= 0) { QImage img; if (img.loadFromData(data.mid(gifPos))) { res.ok=true; res.image=img; res.width=img.width(); res.height=img.height(); return res; } }

    int pos=0;
    const QByteArray magic = cstr(data,pos);
    if (!magic.startsWith("TEXV")) { res.error = "not a TEX file"; return res; }

    int width=0,height=0; quint32 texFormat=0;
    // TEXI
    if (data.mid(pos,4) == "TEXI") {
        cstr(data,pos); // TEXI0001
        bool ok=false;
        (void)u32(data,pos,&ok); pos+=4; // unk/pad
        (void)u32(data,pos,&ok); pos+=4; // flags
        width = int(u32(data,pos,&ok)); pos+=4;
        height = int(u32(data,pos,&ok)); pos+=4;
        (void)u32(data,pos,&ok); pos+=4; // image width
        (void)u32(data,pos,&ok); pos+=4; // image height
        texFormat = u32(data,pos,&ok); pos+=4;
        if(!ok || width<=0 || height<=0 || width>32768 || height>32768){ res.error="invalid TEX dimensions"; return res; }
    }

    // Optional TEXS (spritesheet)
    const int texsPos = data.indexOf("TEXS", pos);
    if (texsPos >= 0 && texsPos < data.indexOf("TEXB", pos < 0 ? 0 : pos) + 0) {
        // best effort parse - not required for first image
    }

    const int texbPos = data.indexOf("TEXB", pos);
    if (texbPos < 0) { res.error = "TEXB container not found"; return res; }
    pos = texbPos;
    const QByteArray texbMagic = cstr(data,pos); // TEXB000x
    bool ok=false;
    quint32 imageCount = 0, mipCount = 1, mipW=0, mipH=0, isCompressed=0, decompSize=0, compSize=0;
    auto parseLegacy = [&](int p0) -> bool {
        int p = p0; bool lok=false;
        quint32 ic=u32(data,p,&lok); p+=4; (void)u32(data,p,&lok); p+=4; (void)u32(data,p,&lok); p+=4; quint32 mc=u32(data,p,&lok); p+=4;
        if(!lok || mc==0 || mc>64 || ic==0 || ic>4096) return false;
        quint32 w=u32(data,p,&lok); p+=4; quint32 h=u32(data,p,&lok); p+=4; quint32 c=u32(data,p,&lok); p+=4; quint32 d=u32(data,p,&lok); p+=4; quint32 cs=u32(data,p,&lok); p+=4;
        if(!lok || w==0 || h==0 || w>32768 || h>32768) return false;
        if(p + int(cs) > data.size()) return false;
        imageCount=ic; mipCount=mc; mipW=w; mipH=h; isCompressed=c; decompSize=d; compSize=cs; pos=p-20; ok=true; return true;
    };
    auto parseV3 = [&](int p0) -> bool {
        int p = p0; bool lok=false;
        quint32 ic=u32(data,p,&lok); p+=4; (void)u32(data,p,&lok); p+=4; quint32 mc=u32(data,p,&lok); p+=4;
        quint32 w=u32(data,p,&lok); p+=4; quint32 h=u32(data,p,&lok); p+=4; quint32 c=u32(data,p,&lok); p+=4; quint32 d=u32(data,p,&lok); p+=4; quint32 cs=u32(data,p,&lok); p+=4;
        if(!lok || mc==0 || mc>64 || ic==0 || ic>4096) return false;
        if(w==0 || h==0 || w>32768 || h>32768) return false;
        if(p + int(cs) > data.size()) return false;
        imageCount=ic; mipCount=mc; mipW=w; mipH=h; isCompressed=c; decompSize=d; compSize=cs; pos=p-20; ok=true; return true;
    };

    const int texbPayloadPos = pos;
    bool parsed = false;
    if (texbMagic == "TEXB0003") {
        parsed = parseV3(texbPayloadPos) || parseLegacy(texbPayloadPos);
    } else {
        parsed = parseLegacy(texbPayloadPos) || parseV3(texbPayloadPos);
    }
    if (!parsed) { res.error="unsupported TEXB layout"; return res; }
    // pos currently points at mipW; read mip header values into locals
    mipW = u32(data,pos,&ok); pos+=4;
    mipH = u32(data,pos,&ok); pos+=4;
    isCompressed = u32(data,pos,&ok); pos+=4;
    decompSize = u32(data,pos,&ok); pos+=4;
    compSize = u32(data,pos,&ok); pos+=4;
    if(!ok || mipCount==0 || mipCount>64 || imageCount>4096){ res.error="unsupported TEXB layout"; return res; }
    if(imageIndex < 0 || quint32(imageIndex) >= imageCount) { /* default to 0 */ }
    if(!ok){ res.error="truncated TEXB mip header"; return res; }
    if(mipW==0||mipH==0||mipW>32768||mipH>32768){ res.error="invalid mip dimensions"; return res; }
    if(decompSize > 512u*1024u*1024u){ res.error="tex mip too large"; return res; }
    if(pos + int(compSize) > data.size()){ res.error="truncated TEXB mip data"; return res; }

    QByteArray payload = data.mid(pos, int(compSize));
    QByteArray decompressed;
    if (isCompressed == 1) {
#ifdef LWE_HAS_LZ4
        decompressed.resize(int(decompSize));
        const int n = LZ4_decompress_safe(payload.constData(), decompressed.data(), payload.size(), decompressed.size());
        if (n < 0 || n != int(decompSize)) { res.error = "LZ4 decompression failed"; return res; }
#else
        res.error = "LZ4 support not available"; return res;
#endif
    } else {
        decompressed = payload;
        if (decompSize > 0 && decompressed.size() > int(decompSize)) decompressed = decompressed.left(int(decompSize));
    }

    const qint64 pixelCount = qint64(mipW) * qint64(mipH);
    QImage img;
    if (decompressed.size() == pixelCount * 4) img = decodeRGBA8(decompressed, int(mipW), int(mipH));
    else if (decompressed.size() == pixelCount * 2) img = decodeRG8(decompressed, int(mipW), int(mipH));
    else if (decompressed.size() == pixelCount) img = decodeR8(decompressed, int(mipW), int(mipH));
    else if (decompressed.size() == ((int(mipW)+3)/4) * ((int(mipH)+3)/4) * 8) img = decodeDXT1(decompressed, int(mipW), int(mipH));
    else if (decompressed.size() == ((int(mipW)+3)/4) * ((int(mipH)+3)/4) * 16) {
        // BC2 vs BC3 ambiguous by size alone; prefer DXT5/BC3 which is more common.
        img = decodeDXT5(decompressed, int(mipW), int(mipH));
        if (img.isNull()) img = decodeBC2(decompressed, int(mipW), int(mipH));
    } else {
        // Try embedded image inside decompressed payload.
        QImage embedded;
        if (embedded.loadFromData(decompressed)) img = embedded;
    }

    if (img.isNull()) { res.error = QStringLiteral("unsupported TEX pixel format (decompressed=%1, %2x%3, fmt=%4)").arg(decompressed.size()).arg(mipW).arg(mipH).arg(texFormat); return res; }
    res.ok = true; res.image = img; res.width = img.width(); res.height = img.height();
    return res;
}

} // namespace lwe
