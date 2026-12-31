// Connecting to PipeWire again and again must not keep memory. No PipeWire server is needed: the library loads its modules
// before it looks for the server, and that is where memory was kept. Run with the memory checker (scripts/test.sh): the
// checker reports, and the program fails, whatever is still held when the program ends. Its numbers on the heap are not
// used here: under the checker they say nothing about the program's own growth.
#include "service/media_streams.h"

#include <QTest>

using namespace argussweep;

class TestMedia : public QObject {
    Q_OBJECT
private Q_SLOTS:
    // Each round opens the connection (as a reading does when the page wants sound or cameras) and closes it again.
    void reconnectingKeepsNoMemory()
    {
        constexpr int kRounds = 300;
        MediaStreams media;
        for (int i = 0; i < kRounds; ++i) {
            (void)media.collect(0);
            media.rest();
        }
    }
};

QTEST_GUILESS_MAIN(TestMedia)
#include "test_media.moc"
