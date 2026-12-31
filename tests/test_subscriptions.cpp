// Who wants what how often: no D-Bus needed.
#include "service/subscriptions.h"

#include "core/constants.h"

#include <QTest>

using namespace argussweep;

class TestSubscriptions : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void fastestClientAndAllTopics()
    {
        Subscriptions all;
        TopicSet cpu, memory;
        cpu.add(Topic::Cpu);
        memory.add(Topic::Memory);
        QVERIFY(all.empty() && all.topics().empty());
        QCOMPARE(all.set("a", 1, cpu), kMinIntervalMs);
        QCOMPARE(all.set("b", 2000, memory), 2000U);
        QCOMPARE(all.set("c", 4'000'000'000U, memory), kMaxIntervalMs);
        QCOMPARE(all.intervalMs(), kMinIntervalMs);
        QVERIFY(all.topics().has(Topic::Cpu) && all.topics().has(Topic::Memory) && !all.topics().has(Topic::Gpu));
        all.remove("a");
        all.remove("unknown");
        QCOMPARE(all.intervalMs(), 2000U);
        QVERIFY(!all.topics().has(Topic::Cpu));
    }
    void topicNames()
    {
        for (std::size_t i = 0; i < kTopicCount; ++i)
            QCOMPARE(topicFromName(topicName(static_cast<Topic>(i))), std::optional(static_cast<Topic>(i)));
        QVERIFY(!topicFromName("everything"));
    }
};
QTEST_APPLESS_MAIN(TestSubscriptions)
#include "test_subscriptions.moc"
