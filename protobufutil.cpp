/**
 * @file protobufutil.cpp
 * @brief ProtobufUtil 实现：Qt 类型桥接、二进制/JSON 编解码与文件持久化
 */
#include "protobufutil.h"

#include <QFile>
#include <QIODevice>

#include <google/protobuf/message.h>
#include <google/protobuf/util/json_util.h>

ProtobufUtil &ProtobufUtil::instance()
{
    static ProtobufUtil s_instance;
    return s_instance;
}

ProtobufUtil::ProtobufUtil()
{
}

QString ProtobufUtil::errorString()
{
    return instance().m_lastError;
}

void ProtobufUtil::fail(const QString &message)
{
    instance().m_lastError = message;
}

QString ProtobufUtil::lastError() const
{
    return m_lastError;
}

// QString → std::string：toUtf8 得到 UTF-8 字节，与 Protobuf string 字段的编码约定一致
std::string ProtobufUtil::toStdString(const QString &text)
{
    return text.toUtf8().toStdString();
}

// std::string → QString：按 UTF-8 解码；显式传长度以兼容中间含 '\0' 的数据
QString ProtobufUtil::toQString(const std::string &text)
{
    return QString::fromUtf8(text.data(), static_cast<int>(text.size()));
}

// QByteArray → std::string：按原始字节拷贝，不解释内容，bytes 字段二进制安全
std::string ProtobufUtil::toStdString(const QByteArray &data)
{
    return std::string(data.constData(), static_cast<std::size_t>(data.size()));
}

// std::string → QByteArray：按原始字节拷贝，bytes 字段二进制安全
QByteArray ProtobufUtil::toQByteArray(const std::string &data)
{
    return QByteArray(data.data(), static_cast<int>(data.size()));
}

// 消息 → 二进制：SerializeToString 写入内部缓冲后一次性拷贝为 QByteArray
QByteArray ProtobufUtil::serialize(const google::protobuf::Message &message)
{
    std::string buffer;
    if (!message.SerializeToString(&buffer))
        return QByteArray();
    return toQByteArray(buffer);
}

// 二进制 → 消息：ParseFromArray 校验 wire format 合法性，非法数据返回 false
bool ProtobufUtil::deserialize(const QByteArray &data,
                               google::protobuf::Message *message, QString *error)
{
    const QString failure = QStringLiteral("Protobuf 反序列化失败: %1");
    if (!message) {
        fail(failure.arg(QStringLiteral("目标消息指针为空")));
        if (error)
            *error = errorString();
        return false;
    }
    if (!message->ParseFromArray(data.constData(), data.size())) {
        fail(failure.arg(QString::fromStdString(message->GetTypeName())));
        if (error)
            *error = errorString();
        return false;
    }
    return true;
}

// 消息 → 可读文本：DebugString 按 UTF-8 输出，可直接打印或记日志
QString ProtobufUtil::debugString(const google::protobuf::Message &message)
{
    return QString::fromStdString(message.DebugString());
}

// 消息 → 二进制文件：整体覆盖写入，写完校验字节数
bool ProtobufUtil::serializeToFile(const google::protobuf::Message &message,
                                   const QString &filePath, QString *error)
{
    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        fail(QStringLiteral("无法写入文件: %1 (%2)").arg(filePath, file.errorString()));
        if (error)
            *error = errorString();
        return false;
    }
    const QByteArray data = serialize(message);
    const qint64 written = file.write(data);
    file.close();
    if (written != data.size()) {
        fail(QStringLiteral("文件写入不完整: %1").arg(filePath));
        if (error)
            *error = errorString();
        return false;
    }
    return true;
}

// 二进制文件 → 消息：整体读取后交给 deserialize 校验
bool ProtobufUtil::deserializeFromFile(const QString &filePath,
                                       google::protobuf::Message *message, QString *error)
{
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        fail(QStringLiteral("无法读取文件: %1 (%2)").arg(filePath, file.errorString()));
        if (error)
            *error = errorString();
        return false;
    }
    const QByteArray data = file.readAll();
    file.close();
    return deserialize(data, message, error);
}

// 消息 → JSON：MessageToJsonString 由 libprotobuf 自带，无需额外链接库
QString ProtobufUtil::toJson(const google::protobuf::Message &message)
{
    std::string json;
    google::protobuf::util::JsonPrintOptions options;
    options.add_whitespace = true;                 // 换行缩进，便于人工阅读
    options.always_print_primitive_fields = true;  // 缺省值字段也输出，便于对账
    const google::protobuf::util::Status status =
        google::protobuf::util::MessageToJsonString(message, &json, options);
    if (!status.ok()) {
        fail(QStringLiteral("JSON 序列化失败: %1")
                 .arg(QString::fromStdString(status.error_message())));
        return QString();
    }
    return toQString(json);
}

// JSON → 消息：遵循 Protobuf JSON 映射规范，未知字段按错误处理以尽早暴露协议不一致
bool ProtobufUtil::fromJson(const QString &json,
                            google::protobuf::Message *message, QString *error)
{
    google::protobuf::util::JsonParseOptions options;
    options.ignore_unknown_fields = false;
    const google::protobuf::util::Status status =
        google::protobuf::util::JsonStringToMessage(toStdString(json), message, options);
    if (!status.ok()) {
        fail(QStringLiteral("JSON 反序列化失败: %1")
                 .arg(QString::fromStdString(status.error_message())));
        if (error)
            *error = errorString();
        return false;
    }
    return true;
}

// 实例级编码：与静态接口共用转换逻辑，错误状态隔离在实例内部
bool ProtobufUtil::encode(const google::protobuf::Message &message,
                          QByteArray *out, QString *error)
{
    m_lastError.clear();
    if (!out) {
        m_lastError = QStringLiteral("输出缓冲指针为空");
        if (error)
            *error = m_lastError;
        return false;
    }
    std::string buffer;
    if (!message.SerializeToString(&buffer)) {
        m_lastError = QStringLiteral("消息编码失败: %1")
                          .arg(QString::fromStdString(message.GetTypeName()));
        if (error)
            *error = m_lastError;
        return false;
    }
    *out = toQByteArray(buffer);
    return true;
}

// 实例级解码：ParseFromArray 校验数据合法性，失败原因记录于实例
bool ProtobufUtil::decode(const QByteArray &data,
                          google::protobuf::Message *message, QString *error)
{
    m_lastError.clear();
    if (!message) {
        m_lastError = QStringLiteral("目标消息指针为空");
        if (error)
            *error = m_lastError;
        return false;
    }
    if (!message->ParseFromArray(data.constData(), data.size())) {
        m_lastError = QStringLiteral("消息解码失败: %1")
                          .arg(QString::fromStdString(message->GetTypeName()));
        if (error)
            *error = m_lastError;
        return false;
    }
    return true;
}