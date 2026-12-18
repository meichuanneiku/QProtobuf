#ifndef PROTOBUFUTIL_H
#define PROTOBUFUTIL_H

#include <QByteArray>
#include <QString>

/** google::protobuf::Message 前置声明，避免在头文件中引入 protobuf 头 */
namespace google {
namespace protobuf {
class Message;
}
}

/**
 * @brief Protobuf 消息与 Qt 类型之间的通用桥接工具（Qt 5.12 / C++11）
 *
 * 与 YamlParser 同风格的两套用法：
 * - 静态便捷接口：QByteArray 序列化/反序列化、文件持久化、JSON 互转、
 *   QString/std::string/QByteArray 与 Protobuf string/bytes 字段的无损转换；
 *   失败原因通过静态 errorString() 查询
 * - 实例级编解码接口：encode()/decode() 不触碰全局错误状态，
 *   适合固定通道内反复收发的场景，错误信息经 lastError() 获取
 *
 * 编码约定：string 字段按 UTF-8 编解码（Protobuf 规范要求），
 * bytes 字段按原始字节拷贝（二进制安全）
 */
class ProtobufUtil
{
public:
    /** 全局单例，静态接口内部通过它记录错误状态 */
    static ProtobufUtil &instance();

    /** 静态接口最近一次失败的原因，成功后为空 */
    static QString errorString();

    // ---------------- Qt 类型与 Protobuf 字段类型互转 ----------------

    /** QString → std::string：按 UTF-8 编码，适用于 string 字段，中文无损 */
    static std::string toStdString(const QString &text);

    /** std::string → QString：按 UTF-8 解码，适用于 string 字段 */
    static QString toQString(const std::string &text);

    /** QByteArray → std::string：按原始字节拷贝，适用于 bytes 字段（二进制安全） */
    static std::string toStdString(const QByteArray &data);

    /** std::string → QByteArray：按原始字节拷贝，适用于 bytes 字段（二进制安全） */
    static QByteArray toQByteArray(const std::string &data);

    // ---------------- 二进制序列化 / 反序列化 ----------------

    /** 消息 → 二进制 QByteArray（Protobuf wire format），失败返回空数组 */
    static QByteArray serialize(const google::protobuf::Message &message);

    /** 二进制 QByteArray → 消息，失败返回 false，原因写入 error 与 errorString() */
    static bool deserialize(const QByteArray &data,
                            google::protobuf::Message *message,
                            QString *error = nullptr);

    /** 消息的可读文本形式（Protobuf DebugString，UTF-8） */
    static QString debugString(const google::protobuf::Message &message);

    // ---------------- 文件持久化 ----------------

    /** 消息 → 二进制文件（整体覆盖写入），失败返回 false 并给出原因 */
    static bool serializeToFile(const google::protobuf::Message &message,
                                const QString &filePath,
                                QString *error = nullptr);

    /** 二进制文件 → 消息（整体读取），失败返回 false 并给出原因 */
    static bool deserializeFromFile(const QString &filePath,
                                    google::protobuf::Message *message,
                                    QString *error = nullptr);

    // ---------------- JSON 互转 ----------------

    /** 消息 → JSON 文本（带缩进、输出缺省值字段），失败返回空串 */
    static QString toJson(const google::protobuf::Message &message);

    /** JSON 文本 → 消息，未知字段按错误处理，失败返回 false 并给出原因 */
    static bool fromJson(const QString &json,
                         google::protobuf::Message *message,
                         QString *error = nullptr);

    // ---------------- 实例级编解码 ----------------

    /** 实例级编码：消息 → 二进制写入 out，失败原因经 lastError() 查询 */
    bool encode(const google::protobuf::Message &message,
                QByteArray *out, QString *error = nullptr);

    /** 实例级解码：二进制 data → 消息，失败原因经 lastError() 查询 */
    bool decode(const QByteArray &data,
                google::protobuf::Message *message, QString *error = nullptr);

    /** 实例最近一次 encode/decode 的错误信息，成功后为空 */
    QString lastError() const;

    /** 允许构造局部实例：实例级 encode/decode 的错误状态与全局单例相互隔离 */
    ProtobufUtil();

private:
    ProtobufUtil(const ProtobufUtil &) = delete;
    ProtobufUtil &operator=(const ProtobufUtil &) = delete;

    /** 记录静态接口的错误信息（供 errorString() 查询） */
    static void fail(const QString &message);

    QString m_lastError;    ///< 实例最近一次编解码的错误信息
};

#endif