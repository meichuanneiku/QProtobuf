/**
 * @file main.cpp
 * @brief Protobuf 集成演示：遥测帧消息的构造、二进制/JSON 编解码与 Qt 类型互转
 *
 * 运行后在当前工作目录生成 telemetry.bin，演示文件持久化往返
 */
#include <QCoreApplication>
#include <QDateTime>
#include <QDebug>

#include "protobufutil.h"
#include "telemetry.pb.h"   // 由 protoc 自动生成于 generated/ 目录

#include <google/protobuf/util/message_differencer.h>

using telemetry::DataPoint;
using telemetry::TelemetryFrame;

/** 构造演示遥测帧：设备 ZYBYB1 的一个采集周期 */
static TelemetryFrame makeSampleFrame()
{
    TelemetryFrame frame;
    frame.set_device_code(ProtobufUtil::toStdString(QStringLiteral("ZYBYB1")));
    frame.set_collect_time_ms(QDateTime::currentMSecsSinceEpoch());
    frame.set_frame_seq(1024);

    DataPoint *point = frame.add_points();
    point->set_signal_code(ProtobufUtil::toStdString(QStringLiteral("ZYBYB1KZGZ")));
    point->set_signal_name(ProtobufUtil::toStdString(QStringLiteral("液位变送器控制柜状态")));
    point->set_value(220.5);
    point->set_unit(ProtobufUtil::toStdString(QStringLiteral("V")));

    point = frame.add_points();
    point->set_signal_code(ProtobufUtil::toStdString(QStringLiteral("FJRYBYBYX")));
    point->set_signal_name(ProtobufUtil::toStdString(QStringLiteral("油燃泵运行压力")));
    point->set_value(45.25);
    point->set_unit(ProtobufUtil::toStdString(QStringLiteral("kPa")));

    // map 字段：扩展属性
    (*frame.mutable_extra())[ProtobufUtil::toStdString(QStringLiteral("channel"))]
        = ProtobufUtil::toStdString(QStringLiteral("CH04"));
    (*frame.mutable_extra())[ProtobufUtil::toStdString(QStringLiteral("batch"))]
        = ProtobufUtil::toStdString(QStringLiteral("B20261215-001"));

    // bytes 字段：QByteArray 原始报文（二进制安全，可含任意字节）
    const QByteArray rawPayload("\x01\x68\x3C\xFF", 4);
    frame.set_raw_payload(ProtobufUtil::toStdString(rawPayload));
    return frame;
}

int main(int argc, char *argv[])
{
    QCoreApplication a(argc, argv);

    // ---- 1. 构造消息并打印可读形式 ----
    const TelemetryFrame frame = makeSampleFrame();
    const QDateTime collectTime = QDateTime::fromMSecsSinceEpoch(frame.collect_time_ms());
    qDebug().noquote() << QStringLiteral("== 1. 构造遥测帧：设备 %1，帧序号 %2，采集时间 %3，数据点 %4 个 ==")
                          .arg(ProtobufUtil::toQString(frame.device_code()))
                          .arg(frame.frame_seq())
                          .arg(collectTime.toString(QStringLiteral("yyyy-MM-dd hh:mm:ss.zzz")))
                          .arg(frame.points_size());
    qDebug().noquote() << ProtobufUtil::debugString(frame);

    // ---- 2. 序列化：消息 → 二进制文件 ----
    const QString binPath = QStringLiteral("telemetry.bin");
    const QByteArray encoded = ProtobufUtil::serialize(frame);
    QString error;
    if (encoded.isEmpty() || !ProtobufUtil::serializeToFile(frame, binPath, &error)) {
        qWarning().noquote() << QStringLiteral("序列化失败: %1").arg(ProtobufUtil::errorString());
        return 1;
    }
    qDebug().noquote() << QStringLiteral("== 2. 序列化完成：内存 %1 字节，文件 %2 ==")
                          .arg(encoded.size()).arg(binPath);

    // ---- 3. 反序列化：二进制文件 → 消息，并做逐字段读取 ----
    TelemetryFrame decoded;
    if (!ProtobufUtil::deserializeFromFile(binPath, &decoded, &error)) {
        qWarning().noquote() << QStringLiteral("反序列化失败: %1").arg(error);
        return 1;
    }
    const bool identical = google::protobuf::util::MessageDifferencer::Equals(frame, decoded);
    qDebug().noquote() << QStringLiteral("== 3. 文件往返一致： %1 ==")
                          .arg(identical ? QStringLiteral("通过") : QStringLiteral("失败"));
    for (int i = 0; i < decoded.points_size(); ++i) {
        const DataPoint &p = decoded.points(i);
        qDebug().noquote() << QStringLiteral("  points[%1] %2（%3）= %4 %5")
                              .arg(i)
                              .arg(ProtobufUtil::toQString(p.signal_code()))
                              .arg(ProtobufUtil::toQString(p.signal_name()))
                              .arg(p.value())
                              .arg(ProtobufUtil::toQString(p.unit()));
    }
    const google::protobuf::Map<std::string, std::string> &extra = decoded.extra();
    for (google::protobuf::Map<std::string, std::string>::const_iterator it = extra.cbegin();
         it != extra.cend(); ++it) {
        qDebug().noquote() << QStringLiteral("  extra[%1] = %2")
                              .arg(ProtobufUtil::toQString(it->first),
                                   ProtobufUtil::toQString(it->second));
    }
    qDebug().noquote() << QStringLiteral("  raw_payload hex =")
                       << ProtobufUtil::toQByteArray(decoded.raw_payload()).toHex(' ');

    // ---- 4. 实例级编解码：QByteArray 内存往返 ----
    ProtobufUtil codec;
    QByteArray channelData;
    TelemetryFrame roundTrip;
    if (!codec.encode(decoded, &channelData, &error)
        || !codec.decode(channelData, &roundTrip, &error)) {
        qWarning().noquote() << QStringLiteral("实例编解码失败: %1").arg(error);
        return 1;
    }
    qDebug().noquote() << QStringLiteral("== 4. QByteArray 内存往返一致： %1 ==")
                          .arg(google::protobuf::util::MessageDifferencer::Equals(decoded, roundTrip)
                                   ? QStringLiteral("通过") : QStringLiteral("失败"));

    // ---- 5. JSON 互转 ----
    const QString json = ProtobufUtil::toJson(frame);
    if (json.isEmpty()) {
        qWarning().noquote() << QStringLiteral("JSON 序列化失败: %1").arg(ProtobufUtil::errorString());
        return 1;
    }
    TelemetryFrame fromJsonFrame;
    if (!ProtobufUtil::fromJson(json, &fromJsonFrame, &error)) {
        qWarning().noquote() << QStringLiteral("JSON 反序列化失败: %1").arg(error);
        return 1;
    }
    qDebug().noquote() << QStringLiteral("== 5. JSON 往返一致： %1，内容如下 ==")
                          .arg(google::protobuf::util::MessageDifferencer::Equals(frame, fromJsonFrame)
                                   ? QStringLiteral("通过") : QStringLiteral("失败"));
    qDebug().noquote() << json;

    // ---- 6. QString / QByteArray 类型转换演示（中文与二进制均无损） ----
    const QString original = QStringLiteral("遥测数据中文转换测试");
    const std::string utf8 = ProtobufUtil::toStdString(original);
    const bool textOk = ProtobufUtil::toQString(utf8) == original;
    const QByteArray binary("\x00\x01\xFF\x7F", 4);
    const bool bytesOk = ProtobufUtil::toQByteArray(ProtobufUtil::toStdString(binary)) == binary;
    qDebug().noquote() << QStringLiteral("== 6. 类型转换：QString 中文往返 %1，QByteArray 二进制往返 %2 ==")
                          .arg(textOk ? QStringLiteral("无损") : QStringLiteral("异常"),
                               bytesOk ? QStringLiteral("无损") : QStringLiteral("异常"));

    return 0;
}
