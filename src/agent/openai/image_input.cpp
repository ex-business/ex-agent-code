#include "image_input.h"
#include <QFile>
#include <QBuffer>
#include <QFileInfo>
#include <QImageReader>
#include <QJsonObject>
#ifdef Q_OS_UNIX
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif
namespace exagent::openai {
bool imageInput(const QJsonArray &paths,QJsonArray &content,QString &error) {
    if(paths.size()>8){error=QStringLiteral("图片最多8张。");return false;}
    qint64 total=0;
    QJsonArray images;
    for(const auto &entry:paths){
        const QString path=entry.toString();QFile file(path);
        if(!entry.isString() || !QFileInfo(path).isAbsolute()) {error=QStringLiteral("图片附件路径无效。");return false;}
#ifdef Q_OS_UNIX
        // 非阻塞打开后核实同一fd为普通文件，FIFO/设备不能阻塞运行事件循环。
        const int fd=::open(QFile::encodeName(path).constData(),O_RDONLY|O_CLOEXEC|O_NONBLOCK|O_NOFOLLOW);
        struct stat info{};
        if(fd<0){error=QStringLiteral("图片附件不可读取。");return false;}
        if(::fstat(fd,&info)!=0 || !S_ISREG(info.st_mode) || !file.open(fd,QIODevice::ReadOnly,QFileDevice::AutoCloseHandle)){
            ::close(fd);error=QStringLiteral("图片附件必须是普通文件。");return false;
        }
#else
        if(!QFileInfo(path).isFile() || !file.open(QIODevice::ReadOnly)){error=QStringLiteral("图片附件不可读取。");return false;}
#endif
        const auto bytes=file.read(8*1024*1024+1);total+=bytes.size();
        if(bytes.isEmpty() || bytes.size()>8*1024*1024 || total>20*1024*1024){error=QStringLiteral("图片单张限8MiB，总计限20MiB。");return false;}
        QBuffer buffer;buffer.setData(bytes);buffer.open(QIODevice::ReadOnly);
        QImageReader reader(&buffer);const auto format=reader.format().toLower();
        // MIME由实际图片格式确定；不依据文件扩展名上传伪装内容。
        QString mime;
        if(format=="png")mime="image/png";else if(format=="jpeg" || format=="jpg")mime="image/jpeg";else if(format=="webp")mime="image/webp";
        else {error=QStringLiteral("API图片仅支持PNG、JPEG、WebP。");return false;}
        const auto size=reader.size();
        if(!reader.canRead() || !size.isValid() || qint64(size.width())*size.height()>64000000){error=QStringLiteral("图片格式损坏或尺寸过大。");return false;}
        images.append(QJsonObject{{"type","input_image"},{"image_url","data:"+mime+";base64,"+QString::fromLatin1(bytes.toBase64())},{"detail","auto"}});
    }
    for(const auto &image:images)content.append(image);
    return true;
}
}
