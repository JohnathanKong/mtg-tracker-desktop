#include "DeviceSync.h"
#include "TrackerPolicy.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QPainter>
#include <QColor>
#include <QVector>
#include <QMetaObject>
#include <QRegularExpression>
#include <QSettings>
#include <QtGlobal>
#include <memory>
#include <stdexcept>
#include <string>
#include <system_error>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace {
constexpr int kMaxPayload = 65536;
constexpr int kChunkSize = 1024;

quint32 crc32(const QByteArray &bytes) {
    quint32 crc = 0xFFFFFFFFu;
    for (unsigned char ch : bytes) {
        crc ^= ch;
        for (int b=0; b<8; ++b)
            crc = (crc >> 1u) ^ ((crc & 1u) ? 0xEDB88320u : 0u);
    }
    return crc ^ 0xFFFFFFFFu;
}

QString hexCrc(quint32 crc) {
    return QStringLiteral("%1").arg(crc, 8, 16, QLatin1Char('0')).toUpper();
}

QStringList list(const QVariant &value) {
    return value.toStringList();
}

struct IconTransfer {
    QString ref;
    QByteArray pixels;
};
// Serialize actual straight RGBA bytes, independent of Qt/CPU byte order.
// The imported PNG is already normalized to 24px. Fail before any serial
// transfer if an image was moved, deleted, or modified into another size.
QString prepareIcon(const QString &source,QVector<IconTransfer> &icons) {
    QImageReader reader(source);
    if(reader.size()!=QSize(24,24))
        throw std::runtime_error("Custom icon must be a readable 24x24 PNG. Reimport the icon in the deck editor.");
    const QImage image=reader.read().convertToFormat(QImage::Format_RGBA8888);
    if(image.size()!=QSize(24,24))
        throw std::runtime_error("Could not decode custom icon. Reimport it in the deck editor.");
    QByteArray bytes;
    bytes.reserve(24*24*4);
    for(int y=0;y<24;++y)
        bytes.append(reinterpret_cast<const char *>(image.constScanLine(y)),24*4);
    const quint32 crc=crc32(bytes);
    if(!crc) throw std::runtime_error("Icon checksum is reserved; choose a different icon.");
    const QString ref=hexCrc(crc);
    for(const auto &existing:icons) if(existing.ref==ref) {
        if(existing.pixels!=bytes) throw std::runtime_error("Two different icons have the same checksum; choose a different image.");
        return ref;
    }
    icons.append(IconTransfer{ref,bytes});
    return ref;
}
QByteArray buildPayload(const QVariantList &profiles, QString &problem,QVector<IconTransfer> &icons) {
    if (profiles.size() > 100) {
        problem = QStringLiteral("Maximum 100 decks per transfer.");
        return {};
    }
    QJsonArray decks;
    for (const QVariant &value : profiles) {
        const QVariantMap deck = value.toMap();
        const QString id = deck.value(QStringLiteral("id")).toString();
        const QString name = deck.value(QStringLiteral("name")).toString();
        const QString commander = deck.value(QStringLiteral("commander")).toString();

        auto fits = [](const QString &s) { return s.toUtf8().size() <= 128; };
        if (id.isEmpty() || name.isEmpty() || !fits(id) || !fits(name) || !fits(commander)) {
            problem = QStringLiteral("A deck name or ID is missing or exceeds 128 UTF-8 bytes.");
            return {};
        }

        const QStringList colors = list(deck.value(QStringLiteral("colors")));
        const QStringList trackers = tracker_policy::withoutRetired(list(deck.value(QStringLiteral("trackers"))));
        if (colors.size() > 5 || trackers.size() > 150) {
            problem = QStringLiteral("A deck has too many selected trackers or colors.");
            return {};
        }

        QJsonArray trackerArray;
        for (const QString &tracker : trackers) {
            if (tracker.isEmpty() || !fits(tracker)) {
                problem = QStringLiteral("One tracker ID exceeds 128 bytes.");
                return {};
            }
            trackerArray.append(tracker);
        }

        QJsonArray customArray;
        const QVariantList customs = deck.value(QStringLiteral("customTrackers")).toList();
        if (customs.size() > 100) {
            problem = QStringLiteral("Maximum 100 custom trackers per deck.");
            return {};
        }
        for (const QVariant &entry : customs) {
            const QVariantMap custom = entry.toMap();
            const QString customId = custom.value(QStringLiteral("id")).toString();
            const QString label = custom.value(QStringLiteral("label")).toString();
            if (customId.isEmpty() || label.isEmpty() || !fits(customId) || !fits(label)) {
                problem = QStringLiteral("A custom tracker has an invalid name or ID.");
                return {};
            }
            QJsonObject definition{
                {QStringLiteral("id"), customId},
                {QStringLiteral("label"), label}
            };
            const QString icon=custom.value(QStringLiteral("icon")).toString();
            if(!icon.isEmpty())
                definition.insert(QStringLiteral("iconRef"),prepareIcon(icon,icons));
            customArray.append(definition);
        }
        QJsonArray emblemArray;
        const auto emblems=deck.value(QStringLiteral("customEmblems")).toList();
        if(emblems.size()>100) {
            problem=QStringLiteral("Maximum 100 custom emblems per deck.");
            return {};
        }
        QStringList emblemIds;
        for(const auto &entry:emblems) {
            const auto emblem=entry.toMap();
            const auto emblemId=emblem.value(QStringLiteral("id")).toString();
            const auto label=emblem.value(QStringLiteral("label")).toString();
            const auto icon=emblem.value(QStringLiteral("icon")).toString();
            if(emblemId.isEmpty() || label.isEmpty() || !fits(emblemId) ||
                !fits(label) || icon.isEmpty() || emblemIds.contains(emblemId)) {
                problem=QStringLiteral("A custom emblem needs a unique ID, a name and an icon.");
                return {};
            }
            emblemIds.append(emblemId);
            emblemArray.append(QJsonObject{
                {QStringLiteral("id"),emblemId},
                {QStringLiteral("label"),label},
                {QStringLiteral("iconRef"),prepareIcon(icon,icons)}
            });
        }

        for (const QString &color : colors) {
            if (color.size() != 1 || !QStringLiteral("WUBRG").contains(color)) {
                problem = QStringLiteral("Unknown mana color in a deck.");
                return {};
            }
        }

        decks.append(QJsonObject{
            {QStringLiteral("id"), id},
            {QStringLiteral("name"), name},
            {QStringLiteral("commander"), commander},
            {QStringLiteral("colors"), QJsonArray::fromStringList(colors)},
            {QStringLiteral("trackers"), trackerArray},
            {QStringLiteral("customTrackers"), customArray},
            {QStringLiteral("customEmblems"), emblemArray},
            {QStringLiteral("startingValues"), QJsonObject::fromVariantMap(deck.value(QStringLiteral("startingValues")).toMap())}
        });
    }

    const QByteArray json = QJsonDocument(QJsonObject{
        {QStringLiteral("version"), 1},
        {QStringLiteral("decks"), decks}
    }).toJson(QJsonDocument::Compact);

    if (json.size() > kMaxPayload) {
        problem = QStringLiteral("Deck metadata exceeds the 64 KB transfer limit.");
        return {};
    }
    return json;
}

struct ArtworkTransfer {
    QString deckId;
    QString fileId;
    QByteArray pixels; // 360 x 360, RGB565 big-endian bytes
};

QVector<ArtworkTransfer> prepareArtwork(const QVariantList &profiles) {
    QVector<ArtworkTransfer> output;
    output.reserve(profiles.size());
    for (const QVariant &value : profiles) {
        const QVariantMap deck = value.toMap();
        const QString source = deck.value(QStringLiteral("artwork")).toString();
        if (source.isEmpty()) continue;
        if (!QFileInfo::exists(source))
            throw std::runtime_error("Artwork file missing: " +
                                     QFileInfo(source).fileName().toStdString());
        QImageReader reader(source);
        reader.setAutoTransform(true);
        const QSize declared = reader.size();
        if (declared.isValid() &&
            (declared.width() > 12000 || declared.height() > 12000))
            throw std::runtime_error("Commander image exceeds 12,000 pixels per dimension.");
        QImage image = reader.read();
        if (image.isNull())
            throw std::runtime_error("Could not decode commander artwork: " +
                                     QFileInfo(source).fileName().toStdString());

        // Remove only narrow, nearly uniform white/transparent padding at
        // the source perimeter. Never trim ordinary bright picture content.
        // A cap prevents a largely white image from being cropped away.
        image=image.convertToFormat(QImage::Format_ARGB32);
        int left=0,top=0,right=image.width(),bottom=image.height();
        const int maxX=image.width()/10,maxY=image.height()/10;
        auto blank=[](QRgb p) {
            return qAlpha(p)<16 || (qRed(p)>=248 && qGreen(p)>=248 && qBlue(p)>=248);
        };
        auto blankRow=[&](int y) {
            int count=0;
            for(int x=left;x<right;++x) if(blank(image.pixel(x,y))) ++count;
            return count*100 >= (right-left)*99;
        };
        auto blankColumn=[&](int x) {
            int count=0;
            for(int y=top;y<bottom;++y) if(blank(image.pixel(x,y))) ++count;
            return count*100 >= (bottom-top)*99;
        };
        while(top<maxY && blankRow(top)) ++top;
        while(image.height()-bottom<maxY && blankRow(bottom-1)) --bottom;
        while(left<maxX && blankColumn(left)) ++left;
        while(image.width()-right<maxX && blankColumn(right-1)) --right;
        if(left || top || right!=image.width() || bottom!=image.height())
            image=image.copy(left,top,right-left,bottom-top);

        // Single aspect-preserving cover crop. No fitted foreground,
        // blurred duplicate, white letterbox, or overlapping image.
        QImage banner(360,360,QImage::Format_RGB32);
        banner.fill(QColor(8,17,22));
        const QImage cover=image.scaled(360,205,Qt::KeepAspectRatioByExpanding,
                                        Qt::SmoothTransformation);
        const int coverX=(cover.width()-360)/2;
        const int coverY=(cover.height()-205)/2;
        QPainter painter(&banner);
        painter.drawImage(0,0,cover.copy(coverX,coverY,360,205));
        painter.end();
        image=std::move(banner);
        QByteArray pixels;
        pixels.reserve(360 * 360 * 2);
        for (int y = 0; y < 360; ++y) {
            const QRgb *row = reinterpret_cast<const QRgb *>(image.constScanLine(y));
            for (int x = 0; x < 360; ++x) {
                const QRgb p = row[x];
                const quint16 rgb = quint16(((qRed(p) >> 3) << 11) |
                                          ((qGreen(p) >> 2) << 5) | (qBlue(p) >> 3));
                pixels.append(char(rgb >> 8));
                pixels.append(char(rgb & 0xFF));
            }
        }
        ArtworkTransfer a;
        a.deckId = deck.value(QStringLiteral("id")).toString();
        a.fileId = hexCrc(crc32(a.deckId.toUtf8()));
        a.pixels = std::move(pixels);
        output.append(std::move(a));
    }
    return output;
}

#ifdef Q_OS_WIN
struct PortHandle {
    HANDLE handle = INVALID_HANDLE_VALUE;
    ~PortHandle() {
        if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle);
    }
};

void writeBytes(HANDLE port, const QByteArray &bytes) {
    int offset = 0;
    while (offset < bytes.size()) {
        DWORD written = 0;
        const DWORD length = DWORD(bytes.size() - offset);
        if (!WriteFile(port, bytes.constData() + offset, length, &written, nullptr)) {
            const DWORD code = GetLastError();
            throw std::runtime_error("USB serial write failed (Windows error " +
                                     std::to_string(code) + ": " +
                                     std::system_category().message(code) + ").");
        }
        if (written == 0) {
            throw std::runtime_error(
                "USB serial write timed out with 0 bytes. Verify native S3 USB firmware, "
                "the COM port and whether another serial monitor is open.");
        }
        offset += int(written);
    }
}

void sendLine(HANDLE port, const QByteArray &line) {
    writeBytes(port, line + '\n');
}

QString readReply(HANDLE port, DWORD timeoutMs) {
    const ULONGLONG deadline = GetTickCount64() + timeoutMs;
    QByteArray buffer;
    while (GetTickCount64() < deadline) {
        char ch = 0;
        DWORD got = 0;
        if (!ReadFile(port, &ch, 1, &got, nullptr))
            throw std::runtime_error("USB serial read failed (port disconnected).");
        if (!got) continue;

        if (ch == '\r') continue;
        if (ch == '\n') {
            const QString line = QString::fromLatin1(buffer).trimmed();
            buffer.clear();
            if (line.startsWith(QStringLiteral("MTG1 ERROR ")))
                throw std::runtime_error(
                    QStringLiteral("Device rejected transfer: %1").arg(line.mid(11)).toStdString());
            if (line.startsWith(QStringLiteral("MTG1 ")))
                return line;
            continue; // Ignore board boot logs, not protocol replies.
        }
        if (buffer.size() >= 160) buffer.clear();
        else buffer.append(ch);
    }
    throw std::runtime_error("No reply from the MTG receiver. Check the USB-C orientation and firmware.");
}

void expectReply(HANDLE port, const QString &expected, DWORD timeoutMs = 5000) {
    const QString actual = readReply(port, timeoutMs);
    if (actual != expected) {
        throw std::runtime_error(
            QStringLiteral("Unexpected device reply: %1 (expected %2)")
                .arg(actual, expected).toStdString());
    }
}

struct TransferStats {
    int artUploaded=0,artReused=0,iconsUploaded=0,iconsReused=0;
};
bool storedAssetMatches(HANDLE port,const QString &kind,const QString &id,
                        const QByteArray &pixels,const QString &checksum,bool supported) {
    if(!supported) return false;
    sendLine(port,QStringLiteral("MTG1 CHECK %1 %2 %3 %4")
        .arg(kind,id).arg(pixels.size()).arg(checksum).toLatin1());
    const QString answer=readReply(port,12000);
    const QString suffix=QStringLiteral(" %1 %2 %3").arg(kind,id,checksum);
    if(answer==QStringLiteral("MTG1 CHECK SAME")+suffix) return true;
    if(answer==QStringLiteral("MTG1 CHECK SEND")+suffix) return false;
    throw std::runtime_error(QStringLiteral("Unexpected asset verification reply: %1").arg(answer).toStdString());
}
template<typename Progress>
TransferStats sendToDevice(const QString &device, const QByteArray &payload, int deckCount,
                  const QVector<ArtworkTransfer> &artworks,
                  const QVector<IconTransfer> &icons,
                  const Progress &progress) {
    const QString portName = QStringLiteral("\\\\.\\") + device;
    const std::wstring wideName = portName.toStdWString();
    PortHandle port;
    port.handle = CreateFileW(wideName.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (port.handle == INVALID_HANDLE_VALUE) {
        const DWORD code = GetLastError();
        throw std::runtime_error("Cannot open " + device.toStdString() +
                                 " (Windows error " + std::to_string(code) + ": " +
                                 std::system_category().message(code) + ").");
    }

    if (!SetupComm(port.handle, 4096, 4096))
        throw std::runtime_error("Cannot initialize serial buffers.");

    DCB dcb{};
    dcb.DCBlength = sizeof(DCB);
    if (!GetCommState(port.handle, &dcb))
        throw std::runtime_error("Cannot read serial port settings.");
    dcb.BaudRate = CBR_115200;
    dcb.ByteSize = 8;
    dcb.Parity = NOPARITY;
    dcb.StopBits = ONESTOPBIT;
    dcb.fBinary = TRUE;
    dcb.fOutxCtsFlow = FALSE;
    dcb.fOutxDsrFlow = FALSE;
    dcb.fOutX = FALSE;
    dcb.fInX = FALSE;
    dcb.fDsrSensitivity = FALSE;
    dcb.fAbortOnError = FALSE;
    // The ESP32-S3 native CDC endpoint expects an open terminal session.
    // On Windows, DTR sometimes is not propagated to USB CDC unless RTS is
    // configured too. Assert both as ordinary CDC control-line state while
    // leaving hardware flow control DISABLED.
    dcb.fDtrControl = DTR_CONTROL_ENABLE;
    dcb.fRtsControl = RTS_CONTROL_ENABLE;
    if (!SetCommState(port.handle, &dcb))
        throw std::runtime_error("Cannot configure serial port at 115200 baud.");

    COMMTIMEOUTS timeouts{};
    timeouts.ReadIntervalTimeout = 40;
    timeouts.ReadTotalTimeoutConstant = 80;
    timeouts.WriteTotalTimeoutConstant = 4000;
    if (!SetCommTimeouts(port.handle, &timeouts))
        throw std::runtime_error("Cannot set serial port timeouts.");

    Sleep(650); // Allow virtual COM enumeration / device startup to settle.
    DWORD serialErrors = 0;
    COMSTAT serialStatus{};
    if (!ClearCommError(port.handle, &serialErrors, &serialStatus))
        throw std::runtime_error("Cannot clear Windows serial error state.");
    PurgeComm(port.handle, PURGE_RXCLEAR | PURGE_TXCLEAR);

    progress(2, QStringLiteral("Connecting to ESP32-S3..."));
    bool handshook = false;
    for (int attempt = 0; attempt < 3; ++attempt) {
        sendLine(port.handle, "MTG1 HELLO");
        try {
            expectReply(port.handle, QStringLiteral("MTG1 READY 1"), 2500);
            handshook = true;
            break;
        } catch (...) {
            if (attempt == 2) throw;
            Sleep(300);
        }
    }
    if (!handshook) throw std::runtime_error("ESP32-S3 did not complete handshake.");

    // Distinguish a stale firmware image from an artwork transfer failure.
    // Require the device to advertise the exact image format and USB chunk size.
    sendLine(port.handle, "MTG1 CAPS");
    const QString capabilities = readReply(port.handle, 5000);
    if (capabilities != QStringLiteral("MTG1 CAPS ART RGB565 360 360 1024")) {
        throw std::runtime_error(
            QStringLiteral("ESP32-S3 artwork protocol mismatch: device replied '%1'. "
                           "Expected RGB565 360x360 artwork and 1024-byte chunks. "
                           "The flashed firmware and desktop application do not agree.")
                .arg(capabilities).toStdString());
    }

    TransferStats stats;
    bool incremental=false;
    sendLine(port.handle,"MTG1 CAPS CHECK");
    try {
        expectReply(port.handle,QStringLiteral("MTG1 CAPS CHECK CRC32"));
        incremental=true;
    } catch(const std::exception &error) {
        // Only an explicit old-receiver rejection allows a fallback.
        // A disconnected port or invalid reply must not silently proceed.
        if(QString::fromUtf8(error.what())!=QStringLiteral("Device rejected transfer: COMMAND"))
            throw;
        progress(3,QStringLiteral("Older firmware: full asset sync."));
    }

    if(!icons.isEmpty()) {
        // The legacy capability reply remains unchanged. Only a library
        // with uploaded icons requires this additional handshake.
        sendLine(port.handle,"MTG1 CAPS ICON");
        try {
            expectReply(port.handle,QStringLiteral("MTG1 CAPS ICON RGBA8888 24 24 1024"),5000);
        } catch(const std::exception &) {
            throw std::runtime_error("This device does not support custom icons/emblems. Flash the updated firmware before syncing.");
        }
        // Commit immutable icon files before the JSON that references them.
        // A failed icon transfer cannot replace the existing deck library.
        for(int i=0;i<icons.size();++i) {
            const auto &icon=icons[i];
            progress(3,QStringLiteral("Checking custom icon %1 of %2...").arg(i+1).arg(icons.size()));
            if(storedAssetMatches(port.handle,QStringLiteral("ICON"),icon.ref,
                                  icon.pixels,icon.ref,incremental)) {
                ++stats.iconsReused;
                continue;
            }
            progress(3,QStringLiteral("Sending custom icon %1 of %2...").arg(i+1).arg(icons.size()));
            sendLine(port.handle,QStringLiteral("MTG1 ICON %1 %2 %1")
                .arg(icon.ref).arg(icon.pixels.size()).toLatin1());
            expectReply(port.handle,QStringLiteral("MTG1 OK"));
            for(int offset=0;offset<icon.pixels.size();offset+=kChunkSize) {
                const QByteArray chunk=icon.pixels.mid(offset,kChunkSize);
                sendLine(port.handle,"MTG1 CHUNK "+QByteArray::number(chunk.size()));
                writeBytes(port.handle,chunk);
                expectReply(port.handle,QStringLiteral("MTG1 NEXT %1")
                    .arg(offset+chunk.size()),5000);
            }
            sendLine(port.handle,"MTG1 COMMIT");
            expectReply(port.handle,QStringLiteral("MTG1 ICON STORED %1 %1").arg(icon.ref),12000);
            ++stats.iconsUploaded;
        }
    }
    const QString checksum = hexCrc(crc32(payload));
    progress(5, QStringLiteral("Device connected; preparing transfer..."));
    sendLine(port.handle,
             QStringLiteral("MTG1 BEGIN %1 %2").arg(payload.size()).arg(checksum).toLatin1());
    expectReply(port.handle, QStringLiteral("MTG1 OK"));

    for (int offset = 0; offset < payload.size(); offset += kChunkSize) {
        const QByteArray chunk = payload.mid(offset, kChunkSize);
        sendLine(port.handle, "MTG1 CHUNK " + QByteArray::number(chunk.size()));
        writeBytes(port.handle, chunk);
        const int total = offset + chunk.size();
        expectReply(port.handle, QStringLiteral("MTG1 NEXT %1").arg(total), 5000);
        progress(5 + int((90.0 * total) / payload.size()),
                 QStringLiteral("Transferring deck profiles... %1 / %2 bytes")
                     .arg(total).arg(payload.size()));
    }

    progress(96, QStringLiteral("Verifying and storing on the device..."));
    sendLine(port.handle, "MTG1 COMMIT");
    expectReply(port.handle,
                QStringLiteral("MTG1 STORED %1 %2").arg(deckCount).arg(checksum),
                12000);
    // Artwork is transferred after verified profile metadata, each deck in
    // a separate CRC-checked atomic file transfer on ESP32-S3 SPIFFS.
    for (int artIndex = 0; artIndex < artworks.size(); ++artIndex) {
        const ArtworkTransfer &art = artworks[artIndex];
        const QString artChecksum = hexCrc(crc32(art.pixels));
        progress(96,QStringLiteral("Checking commander artwork %1 of %2...")
                     .arg(artIndex+1).arg(artworks.size()));
        if(storedAssetMatches(port.handle,QStringLiteral("ART"),art.fileId,
                              art.pixels,artChecksum,incremental)) {
            ++stats.artReused;
            progress(96+int((4.0*(artIndex+1))/artworks.size()),
                QStringLiteral("Artwork %1/%2 unchanged; skipped.")
                    .arg(artIndex+1).arg(artworks.size()));
            continue;
        }
        progress(96, QStringLiteral("Sending commander artwork %1 of %2...")
                     .arg(artIndex + 1).arg(artworks.size()));
        sendLine(port.handle, QStringLiteral("MTG1 ART %1 %2 %3")
                 .arg(art.fileId).arg(art.pixels.size()).arg(artChecksum).toLatin1());
        expectReply(port.handle, QStringLiteral("MTG1 OK"));
        for (int offset = 0; offset < art.pixels.size(); offset += kChunkSize) {
            const QByteArray chunk = art.pixels.mid(offset, kChunkSize);
            sendLine(port.handle, "MTG1 CHUNK " + QByteArray::number(chunk.size()));
            writeBytes(port.handle, chunk);
            expectReply(port.handle, QStringLiteral("MTG1 NEXT %1")
                        .arg(offset + chunk.size()), 5000);
        }
        sendLine(port.handle, "MTG1 COMMIT");
        expectReply(port.handle,
                    QStringLiteral("MTG1 ART STORED %1 %2")
                        .arg(art.fileId, artChecksum), 12000);
        ++stats.artUploaded;
        progress(96 + int((4.0 * (artIndex + 1)) / artworks.size()),
                 QStringLiteral("Artwork %1/%2 verified on device.")
                   .arg(artIndex + 1).arg(artworks.size()));
    }
    progress(100, QStringLiteral("Sync verified: %1 decks; %2 images uploaded, %3 unchanged.")
        .arg(deckCount).arg(stats.artUploaded+stats.iconsUploaded)
        .arg(stats.artReused+stats.iconsReused));
    return stats;
}
#endif
} // namespace

DeviceSync::DeviceSync(QObject *parent) : QObject(parent) {
    m_lastPort=QSettings().value(QStringLiteral("device/lastPort")).toString().trimmed().toUpper();
    refreshPorts();
}

DeviceSync::~DeviceSync() {
    if (m_thread) m_thread->wait(); // Don't destroy the receiver of queued callbacks early.
}

void DeviceSync::refreshPorts() {
    QStringList found;
#ifdef Q_OS_WIN
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DEVICEMAP\\SERIALCOMM",
                      0, KEY_READ, &key) == ERROR_SUCCESS) {
        DWORD index = 0;
        while (true) {
            WCHAR name[256]{};
            WCHAR value[256]{};
            DWORD nameLength = 255;
            DWORD valueBytes = sizeof(value);
            DWORD type = 0;
            const LONG code = RegEnumValueW(key, index++, name, &nameLength, nullptr,
                                            &type, reinterpret_cast<BYTE *>(value), &valueBytes);
            if (code == ERROR_NO_MORE_ITEMS) break;
            if (code != ERROR_SUCCESS) continue;
            if (type == REG_SZ && valueBytes >= sizeof(WCHAR) &&
                valueBytes <= sizeof(value)) {
                value[255] = L'\0';
                const QString com = QString::fromWCharArray(value);
                if (!com.isEmpty() && !found.contains(com)) found.append(com);
            }
        }
        RegCloseKey(key);
    }
#endif
    found.sort(Qt::CaseInsensitive);
    if (m_ports != found) {
        m_ports = found;
        emit portsChanged();
    }
}

void DeviceSync::updateProgress(int percent, const QString &message) {
    if (m_progress != percent) {
        m_progress = percent;
        emit progressChanged();
    }
    m_status = message;
    emit statusChanged();
}

void DeviceSync::complete(bool success, const QString &detail, int deckCount) {
    m_busy = false;
    emit busyChanged();
    m_status = detail;
    emit statusChanged();
    if (success) emit syncSucceeded(deckCount);
    else emit syncFailed(detail);
}

void DeviceSync::sync(const QString &port, const QVariantList &decks) {
    if (m_busy) return;
    const QString chosen=port.trimmed().toUpper();
    const QRegularExpression portPattern(QStringLiteral("^COM[0-9]{1,3}$"));
    if(!portPattern.match(chosen).hasMatch()) {
        complete(false,QStringLiteral("Choose a valid serial port such as COM3."),0);
        return;
    }
    if(chosen!=m_lastPort) {
        m_lastPort=chosen;
        QSettings().setValue(QStringLiteral("device/lastPort"),m_lastPort);
        emit lastPortChanged();
    }
    if (decks.isEmpty()) {
        complete(false, QStringLiteral("Create at least one saved deck before syncing."), 0);
        return;
    }

    m_busy = true;
    emit busyChanged();
    updateProgress(0, QStringLiteral("Preparing %1 deck profiles...").arg(decks.size()));
    const int deckCount = decks.size();

    struct Result { bool success = false; QString detail; };
    auto result = std::make_shared<Result>();

    QThread *thread = QThread::create([this, chosen, decks, deckCount, result] {
        auto progress = [this](int percent, const QString &message) {
            QMetaObject::invokeMethod(this, [this, percent, message] {
                updateProgress(percent, message);
            }, Qt::QueuedConnection);
        };

        try {
#ifdef Q_OS_WIN
            QString problem;
            QVector<IconTransfer> icons;
            const QByteArray payload=buildPayload(decks,problem,icons);
            if(payload.isEmpty()) throw std::runtime_error(problem.toStdString());
            QVector<ArtworkTransfer> artworks = prepareArtwork(decks);
            const auto stats=sendToDevice(chosen,payload,deckCount,artworks,icons,progress);
            result->success = true;
            result->detail = QStringLiteral(
                "Verified: %1 decks. Commander artwork: %2 uploaded, %3 unchanged. Custom icons: %4 uploaded, %5 unchanged.")
                .arg(deckCount).arg(stats.artUploaded).arg(stats.artReused)
                .arg(stats.iconsUploaded).arg(stats.iconsReused);
            if(artworks.isEmpty()) result->detail+=QStringLiteral(" Import commander artwork to display it on the device.");
#else
            result->detail = QStringLiteral("USB COM sync currently requires Windows.");
#endif
        } catch (const std::exception &e) {
            result->detail = QString::fromUtf8(e.what());
        }
    });

    m_thread = thread;
    connect(thread, &QThread::finished, this, [this, result, thread, deckCount] {
        if (m_thread == thread) m_thread = nullptr;
        complete(result->success, result->detail, deckCount);
    });
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    thread->start();
}
