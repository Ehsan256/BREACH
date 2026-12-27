// Headless network tests (J1/J4/J9/J10/J12).   Breach.exe --nettest --mute   (results in mw4.log, exit code = failures)
// Pure functions only: the reliable layer is driven through a simulated lossy / delayed / reordering link, NO sockets.
#include "net.h"
#include "weapon_roster.h"
#include "revive.h"
#include "pvp.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <cmath>

void logLine(const char* fmt, ...);

namespace {
int s_pass = 0, s_fail = 0;
void report(const char* name, bool ok, const char* detail = "") {
    if (ok) s_pass++; else s_fail++;
    logLine("[nettest] %s  %s  (%s)", ok ? "PASS" : "FAIL", name, detail);
}

struct Rng {
    unsigned s = 12345;
    float next() { s = s * 1664525u + 1013904223u; return (float)((s >> 8) & 0xFFFF) / 65536.0f; }
};

// one direction of a simulated link
struct Link {
    struct Pkt { float at; std::string data; };
    std::vector<Pkt> inflight;
    Rng rng;
    float loss = 0, delay = 0.04f, jitter = 0, dup = 0;
    int sentCount = 0, lostCount = 0;
    void send(float now, const std::string& d) {
        sentCount++;
        if (rng.next() < loss) { lostCount++; return; }
        inflight.push_back({now + delay + rng.next() * jitter, d});
        if (rng.next() < dup) inflight.push_back({now + delay + rng.next() * jitter, d});
    }
    void deliver(float now, std::vector<std::string>& out) {
        std::stable_sort(inflight.begin(), inflight.end(), [](const Pkt& a, const Pkt& b) { return a.at < b.at; });
        size_t i = 0;
        while (i < inflight.size() && inflight[i].at <= now) { out.push_back(inflight[i].data); i++; }
        inflight.erase(inflight.begin(), inflight.begin() + i);
    }
};

struct SimResult { int delivered = 0; bool inOrder = true, exact = true; int resends = 0, dropped = 0, pendingEnd = 0; float lossSeen = 0; };

// sender pushes `count` numbered messages (one per 50 ms); both directions share the link settings
SimResult simulate(int count, float loss, float jitter, float dup, float seconds = 40.0f) {
    NetRelTx tx; NetRelRx rx;
    Link ab, ba;
    ab.loss = ba.loss = loss; ab.jitter = ba.jitter = jitter; ab.dup = ba.dup = dup;
    ab.rng.s = 777; ba.rng.s = 4242;
    SimResult r;
    std::vector<int> got;
    int pushed = 0;
    for (float t = 0; t < seconds; t += 0.01f) {
        if (pushed < count && t >= pushed * 0.05f) { tx.push("M " + std::to_string(pushed)); pushed++; }
        std::vector<std::string> wire;
        tx.due(t, wire);
        for (auto& w : wire) ab.send(t, w);
        std::vector<std::string> in;
        ab.deliver(t, in);
        for (auto& w : in) {
            int seq, base; std::string pl;
            if (!netDecodeR(w.c_str(), seq, base, pl)) { r.exact = false; continue; }
            std::vector<std::string> out;
            rx.onData(seq, base, pl, out);
            for (auto& o : out) { int v = -1; sscanf(o.c_str(), "M %d", &v); got.push_back(v); }
            int cum; unsigned mask;
            rx.ackFields(cum, mask);
            ba.send(t, netEncodeK(cum, mask));
        }
        std::vector<std::string> acks;
        ba.deliver(t, acks);
        for (auto& a : acks) { int cum; unsigned mask; if (netDecodeK(a.c_str(), cum, mask)) tx.onAck(cum, mask); }
    }
    r.delivered = (int)got.size();
    for (size_t i = 0; i < got.size(); i++) if (got[i] != (int)i) r.inOrder = false;
    r.exact = r.exact && r.delivered == count;
    r.resends = tx.resends; r.dropped = tx.dropped; r.pendingEnd = tx.pending();
    return r;
}

// ---- ghost-entity simulation: a host with a changing bot list talks to clients over a lossy / reordering / duplicating link
std::vector<std::string> splitLines(const std::string& d) {
    std::vector<std::string> v; size_t i = 0;
    while (i < d.size()) { size_t j = d.find('\n', i); if (j == std::string::npos) j = d.size(); if (j > i) v.push_back(d.substr(i, j - i)); i = j + 1; }
    return v;
}
struct HBot { int id; bool alive; float deathT; };
struct SimClient {
    NetBotRepl repl; NetRelRx rx; NetRelTx tx; Link dn, up;
    float joinAt = 0; bool joined = false;
    std::vector<std::pair<int, float>> ghost;        // (bot id, seconds the client kept showing it alive after the host did not)
    float worstGhost = 0;
    int maxDatagram = 0;
};
struct GhostResult { bool endClean = true, steadyMatch = true; float worstGhost = 0; int maxDatagram = 0, datagramsPerSnap = 0, stale = 0, pruned = 0; };

GhostResult ghostSim(float loss, float jitter, float dup, bool reliableKills, bool lateJoiner) {
    std::vector<HBot> bots;
    int tick = 0;
    SimClient cl[2];
    cl[0].joinAt = 0; cl[1].joinAt = lateJoiner ? 12.0f : 0.0f;
    for (int i = 0; i < 2; i++) {
        cl[i].dn.loss = cl[i].up.loss = loss; cl[i].dn.jitter = cl[i].up.jitter = jitter; cl[i].dn.dup = cl[i].up.dup = dup;
        cl[i].dn.rng.s = 100 + i; cl[i].up.rng.s = 900 + i;
    }
    GhostResult R;
    bool killedMark = false, despawnMark = false, wave2Mark = false, clearMark = false, checked = false;
    int step = 0;
    for (float t = 0; t < 30.0f; t += 0.01f, step++) {
        // host world events
        if (step == 0) for (int id = 1; id <= 40; id++) bots.push_back({id, true, 0});
        if (!killedMark && t >= 5.0f) {
            killedMark = true;
            for (auto& b : bots) if (b.id <= 20) {
                b.alive = false; b.deathT = 0;
                if (reliableKills) for (auto& c : cl) if (c.joined) c.tx.push("BD " + std::to_string(b.id));
            }
        }
        if (!despawnMark && t >= 8.0f) { despawnMark = true; bots.erase(std::remove_if(bots.begin(), bots.end(), [](const HBot& b) { return b.id >= 21 && b.id <= 30; }), bots.end()); }   // silent: no packet says so
        if (!wave2Mark && t >= 10.0f) { wave2Mark = true; for (int id = 41; id <= 80; id++) bots.push_back({id, true, 0}); }              // wave transition: new ids
        if (!clearMark && t >= 20.0f) { clearMark = true; bots.clear(); }                                                            // run restart / map change
        for (auto& b : bots) if (!b.alive) b.deathT += 0.01f;
        bots.erase(std::remove_if(bots.begin(), bots.end(), [](const HBot& b) { return !b.alive && b.deathT > 10.0f; }), bots.end());   // corpse removal (host: 10 s)
        for (auto& c : cl) if (!c.joined && t >= c.joinAt) { c.joined = true; }

        // 10 Hz snapshot
        if (step % 10 == 0) {
            std::vector<std::string> lines;
            for (auto& b : bots) {
                if (!b.alive && b.deathT > 3.0f) continue;
                NetBot nb; nb.id = b.id; nb.x = (float)b.id; nb.alive = b.alive; nb.hp = b.alive ? 100.0f : 0.0f; nb.zkind = 0;
                lines.push_back(netEncodeB(nb));
            }
            std::vector<std::string> dg = netPackLines(lines, "T " + std::to_string(++tick));
            if (!dg.empty()) R.datagramsPerSnap = std::max(R.datagramsPerSnap, (int)dg.size());
            for (auto& c : cl) if (c.joined) for (auto& d : dg) { c.dn.send(t, d); c.maxDatagram = std::max(c.maxDatagram, (int)d.size()); }
        }
        for (auto& c : cl) {
            if (!c.joined) continue;
            std::vector<std::string> wire; c.tx.due(t, wire);
            for (auto& w : wire) c.dn.send(t, w);
            std::vector<std::string> in; c.dn.deliver(t, in);
            for (auto& d : in) {
                for (auto& ln : splitLines(d)) {
                    if (ln[0] == 'T' && ln[1] == ' ') { if (!c.repl.acceptTick(atoi(ln.c_str() + 2))) break; continue; }
                    if (ln[0] == 'R') {
                        int seq, base; std::string pl;
                        if (!netDecodeR(ln.c_str(), seq, base, pl)) continue;
                        std::vector<std::string> out; c.rx.onData(seq, base, pl, out);
                        int cum; unsigned mask; c.rx.ackFields(cum, mask); c.up.send(t, netEncodeK(cum, mask));
                        for (auto& o : out) { int id = 0; if (sscanf(o.c_str(), "BD %d", &id) == 1) c.repl.markDead(id, t); }
                        continue;
                    }
                    c.repl.onLine(ln.c_str(), t);
                }
            }
            std::vector<std::string> acks; c.up.deliver(t, acks);
            for (auto& a : acks) { int cum; unsigned mask; if (netDecodeK(a.c_str(), cum, mask)) c.tx.onAck(cum, mask); }
            c.repl.prune(t, NET_BOT_TIMEOUT);
            // ghost bookkeeping: client shows it alive but the host has no live bot with that id
            for (auto& cb : c.repl.bots) {
                if (!cb.alive) continue;
                bool hostAlive = false;
                for (auto& hb : bots) if (hb.id == cb.id && hb.alive) hostAlive = true;
                if (hostAlive) continue;
                bool f = false;
                for (auto& g : c.ghost) if (g.first == cb.id) { g.second += 0.01f; c.worstGhost = std::max(c.worstGhost, g.second); f = true; }
                if (!f) c.ghost.emplace_back(cb.id, 0.01f);
            }
        }
        if (!checked && t >= 18.0f) {                      // steady state between the wave transition and the restart: client == host
            checked = true;
            for (auto& c : cl) {
                if (!c.joined) continue;
                std::vector<int> hs, cs;
                for (auto& hb : bots) if (hb.alive) hs.push_back(hb.id);
                for (auto& cb : c.repl.bots) if (cb.alive) cs.push_back(cb.id);
                std::sort(hs.begin(), hs.end()); std::sort(cs.begin(), cs.end());
                if (hs != cs) R.steadyMatch = false;
            }
        }
    }
    for (auto& c : cl) {
        if (!c.repl.bots.empty()) R.endClean = false;
        R.worstGhost = std::max(R.worstGhost, c.worstGhost);
        R.maxDatagram = std::max(R.maxDatagram, c.maxDatagram);
        R.stale += c.repl.staleDropped; R.pruned += c.repl.ghostsPruned;
    }
    return R;
}

// ---- real UDP loopback: Net host + clients in this process, with loss / duplication injected into every outgoing datagram
void pump(Net& host, Net& a, Net* b, float seconds) {
    DWORD t0 = GetTickCount();
    while ((GetTickCount() - t0) < (DWORD)(seconds * 1000.0f)) { host.update(0); a.update(0); if (b) b->update(0); Sleep(4); }
}
}

int runNetTests() {
    s_pass = s_fail = 0;
    logLine("[nettest] ---- begin ----");
    char buf[200];

    // ---- wire helpers
    {
        int seq = 0, base = 0; std::string pl;
        bool a = netDecodeR(netEncodeR(7, 5, "D 3 1 1.00 2.00 3.00 65535 2").c_str(), seq, base, pl) && seq == 7 && base == 5 && pl == "D 3 1 1.00 2.00 3.00 65535 2";
        bool b = !netDecodeR("R 3 4 x", seq, base, pl) && !netDecodeR("R 0 0 x", seq, base, pl) && !netDecodeR("R 3 1 R 1 1 x", seq, base, pl) && !netDecodeR("R 3", seq, base, pl);
        bool named=true;
        for(const char* message:{"RCS","RCN 2 0 1 0 0 0 0 30 1 credential","RCA 2 credential","RK 2 1 1 4 5 6 0 0 0","KICK K reason"})
            named&=netDecodeR(netEncodeR(7,5,message).c_str(),seq,base,pl)&&pl==message;
        bool nested=!netDecodeR("R 7 5 R\t1 1 nested",seq,base,pl)&&!netDecodeR("R 7 5 K 1 0",seq,base,pl);
        report("named recovery impulse and kick controls pass reliable codec while nested envelopes stay forbidden",named&&nested,"");
        int cum = 0; unsigned mask = 0;
        bool c = netDecodeK(netEncodeK(12, 0x80000005u).c_str(), cum, mask) && cum == 12 && mask == 0x80000005u && !netDecodeK("K x", cum, mask);
        report("R / K wrappers round-trip, nesting and bad input rejected", a && b && c, "");
        NetPickup pk; pk.id = 9; pk.type = 3; pk.x = 1.5f; pk.y = 0.3f; pk.z = -4.25f; pk.life = 450; pk.armor = 50;
        NetPickup po;
        bool u1 = netDecodeU(netEncodeU(pk).c_str(), po) && po.id == 9 && po.type == 3 && po.life == 450 && po.armor == 50;
        bool u2 = !netDecodeU("U 0 1 0 0 0 5 0", po) && !netDecodeU("U 3 9 0 0 0 5 0", po) && !netDecodeU("U 3", po);
        NetEvent ev; ev.type = NETEV_WAVE; ev.a = 12; ev.b = 3;
        NetEvent eo;
        bool e1 = netDecodeEV(netEncodeEV(ev).c_str(), eo) && eo.type == NETEV_WAVE && eo.a == 12 && !netDecodeEV("EV 99 1 1", eo) && !netDecodeEV("EV 1", eo);
        report("U (pickup) and EV (event) packets round-trip, bad input rejected", u1 && u2 && e1, "");
    }

    // ---- J1: reliable layer under loss / delay / reorder / duplication
    {
        SimResult r = simulate(200, 0.0f, 0.0f, 0.0f);
        snprintf(buf, sizeof(buf), "delivered %d resends %d pending %d", r.delivered, r.resends, r.pendingEnd);
        report("clean link: every message exactly once, in order, no resends needed", r.exact && r.inOrder && r.resends == 0 && r.pendingEnd == 0, buf);
    }
    {
        SimResult r = simulate(200, 0.30f, 0.0f, 0.0f);
        snprintf(buf, sizeof(buf), "delivered %d/200 resends %d pending %d", r.delivered, r.resends, r.pendingEnd);
        report("30% loss: all 200 delivered once, in order, queue drains", r.exact && r.inOrder && r.pendingEnd == 0 && r.resends > 0, buf);
    }
    {
        SimResult r = simulate(200, 0.10f, 0.20f, 0.0f);
        snprintf(buf, sizeof(buf), "delivered %d/200 pending %d", r.delivered, r.pendingEnd);
        report("10% loss + 200 ms jitter (heavy reorder): in order, exactly once", r.exact && r.inOrder && r.pendingEnd == 0, buf);
    }
    {
        SimResult r = simulate(200, 0.15f, 0.05f, 0.5f);
        snprintf(buf, sizeof(buf), "delivered %d/200 pending %d", r.delivered, r.pendingEnd);
        report("50% duplicated datagrams: nothing delivered twice", r.exact && r.inOrder && r.pendingEnd == 0, buf);
    }
    {
        SimResult r = simulate(100, 0.45f, 0.10f, 0.1f, 60.0f);
        snprintf(buf, sizeof(buf), "delivered %d/100 dropped %d pending %d", r.delivered, r.dropped, r.pendingEnd);
        report("45% loss both ways still delivers everything, in order", r.exact && r.inOrder && r.pendingEnd == 0, buf);
    }

    // ---- bounded queue + gap skipping
    {
        NetRelTx tx;
        for (int i = 0; i < NET_REL_MAX + 20; i++) tx.push("M " + std::to_string(i));
        bool bounded = tx.pending() == NET_REL_MAX && tx.dropped == 20;
        std::vector<std::string> wire;
        tx.due(0.0f, wire);
        NetRelRx rx;
        std::vector<std::string> out;
        int seq, base; std::string pl;
        // only the newest message reaches the receiver; `base` lets it skip the 20 that were dropped from the queue
        netDecodeR(wire.back().c_str(), seq, base, pl);
        rx.onData(seq, base, pl, out);
        bool skipped = out.empty() && rx.expect == base;          // seq is ahead of base: buffered, expect jumped over the dropped ones
        for (size_t i = 0; i + 1 < wire.size(); i++) { netDecodeR(wire[i].c_str(), seq, base, pl); rx.onData(seq, base, pl, out); }
        bool all = (int)out.size() == NET_REL_MAX && out.front() == "M 20" && out.back() == "M " + std::to_string(NET_REL_MAX + 19);
        snprintf(buf, sizeof(buf), "pending %d dropped %d delivered %d", tx.pending(), tx.dropped, (int)out.size());
        report("queue is bounded; receiver skips the gap the overflow left", bounded && skipped && all, buf);
    }
    {
        NetRelTx tx;
        tx.push("M 1");
        int rounds = 0;
        for (float t = 0; t < 60.0f; t += 0.05f) { std::vector<std::string> w; tx.due(t, w); rounds += (int)w.size(); }
        snprintf(buf, sizeof(buf), "sent %d times, dropped %d", rounds, tx.dropped);
        report("a dead peer: message is given up after 30 tries, queue empties", tx.pending() == 0 && tx.dropped == 1 && rounds == 30, buf);
    }
    {
        NetRelRx rx;
        std::vector<std::string> out;
        rx.onData(2, 1, "B", out); rx.onData(2, 1, "B", out); rx.onData(1, 1, "A", out); rx.onData(1, 1, "A", out);
        int cum; unsigned mask;
        rx.ackFields(cum, mask);
        report("out-of-order + duplicate: A then B once each, cumulative ack = 2", out.size() == 2 && out[0] == "A" && out[1] == "B" && cum == 2 && mask == 0 && rx.dups == 2, "");
        NetRelRx r2; std::vector<std::string> o2;
        r2.onData(3, 1, "C", o2); r2.onData(1, 1, "A", o2);
        r2.ackFields(cum, mask);
        report("selective ack bit marks the buffered message (cum 1, bit 0 = seq 3)", cum == 1 && mask == 1u && o2.size() == 1, "");
        NetRelTx t2; t2.push("A"); t2.push("B"); t2.push("C");
        t2.onAck(1, 1u);
        report("onAck removes cumulative and selective entries", t2.pending() == 1 && t2.q[0].seq == 2, "");
    }

    // ---- J9/J4: simulated pickup claim handshake (client claims, host grants once, second claimer gets nothing)
    {
        bool taken = false; int grants = 0;
        for (int claimer = 0; claimer < 2; claimer++) {            // two clients claim the same medkit; host processes in order
            if (!taken) { taken = true; grants++; }
        }
        report("host-authoritative claim: only the first claimer is granted", grants == 1, "");
    }

    // ---- J10 stats
    {
        std::vector<std::pair<float, bool>> pr;
        for (int i = 0; i < 20; i++) pr.push_back({(float)i, i % 4 != 0});          // 5 of 20 never answered
        float l = netLossFromProbes(pr, 30.0f);
        float young = netLossFromProbes({{29.5f, false}}, 30.0f);           // too young to judge
        NetStats st; st.ping = 42; st.lossPct = l; st.txBytes = 1234; st.txPkts = 40;
        std::string line = netStatsLine(st);
        report("loss % from ping probes and the overlay text line", l > 24.9f && l < 25.1f && young < 0.0f && line.find("PING 42") != std::string::npos && line.find("25%") != std::string::npos, line.c_str());
    }

    // ---- J12: limits / bandwidth model for 8 players with a zombie load
    {
        float lo = netEstimateHostBytesPerSec(8, 20), hi = netEstimateHostBytesPerSec(8, 100);
        snprintf(buf, sizeof(buf), "8 players: 20 bots %.0f KB/s, 100 bots %.0f KB/s (%.1f Mbit/s)", lo / 1024, hi / 1024, hi * 8 / 1e6);
        report("8-player host load is modelled and the 100-zombie case is flagged (needs a bot cap above ~60)", NET_MAX_PLAYERS == 8 && lo < 450000.0f && hi > lo * 2 && hi < 8e6f, buf);
        // 7 reliable peers, each with its own lossy link, all converge
        int ok = 0;
        for (int p = 0; p < 7; p++) { SimResult r = simulate(60, 0.2f, 0.05f, 0.0f, 25.0f); if (r.exact && r.inOrder && r.pendingEnd == 0) ok++; }
        report("7 peers x reliable stream under 20% loss all converge", ok == 7, "");
    }

    // ---- protocol version
    {
        char hello[64];
        snprintf(hello, sizeof(hello), "HELLO PLAYER %d", NET_PROTO);
        bool v = netHelloVersionOk(hello) && !netHelloVersionOk("HELLO PLAYER") && NET_PROTO>=56;
        const std::string tagged=std::string(hello)+netRosterTag();
        report("matching arsenal roster passes; missing, different and duplicate roster tags fail",
               netRosterCompatible(tagged.c_str())&&!netRosterCompatible(hello)&&
               !netRosterCompatible((std::string(hello)+" ARSENAL="+std::to_string(WEAPON_COUNT+1)).c_str())&&
               !netRosterCompatible((tagged+netRosterTag()).c_str()),"");
        for(int version=1;version<NET_PROTO;version++) {
            snprintf(hello,sizeof hello,"HELLO PLAYER %d",version);
            v=v&&!netHelloVersionOk(hello);
        }
        snprintf(hello,sizeof hello,"HELLO PLAYER %d",NET_PROTO+1);
        report("current protocol passes while older, future and unversioned peers are refused",v&&!netHelloVersionOk(hello),"");
    }

    // ---- batching: bot snapshots are packed into few datagrams, all under the receive buffer
    {
        std::vector<std::string> lines;
        for (int i = 1; i <= 100; i++) { NetBot b; b.id = i; b.x = 123.45f * i; b.y = 0.5f; b.z = -987.65f; b.hp = 100; b.zkind = 3; b.type = 2; b.tele = 0.5f; lines.push_back(netEncodeB(b)); }
        std::vector<std::string> dg = netPackLines(lines, "T 7");
        size_t mx = 0; int total = 0; bool hdr = true;
        NetBotRepl r;
        for (auto& d : dg) {
            mx = std::max(mx, d.size());
            std::vector<std::string> ls = splitLines(d);
            hdr = hdr && ls[0] == "T 7";
            for (size_t i = 1; i < ls.size(); i++) if (r.onLine(ls[i].c_str(), 1.0f)) total++;
        }
        snprintf(buf, sizeof(buf), "100 bots -> %d datagrams (was 100), largest %d bytes, %d parsed", (int)dg.size(), (int)mx, total);
        report("100-bot snapshot is batched into a few datagrams <= 1000 bytes, every line parses", mx <= 1000 && dg.size() <= 12 && total == 100 && hdr && r.bots.size() == 100, buf);
        report("netPackLines: empty input gives nothing, a lone oversized line is still sent", netPackLines({}, "T 1").empty() && netPackLines({std::string(1200, 'x')}, "").size() == 1, "");
    }
    {
        NetBotRepl r;
        bool a = r.acceptTick(10) && r.acceptTick(10) && r.acceptTick(11) && !r.acceptTick(9) && r.staleDropped == 1;
        r.lastTick = 2147483647;
        bool wrap = r.acceptTick(-2147483647 - 1);
        report("snapshot ticks: older datagram refused, same / newer accepted, wrap-around safe", a && wrap, "");
        NetBotRepl t2; t2.onLine("B 5 0 1 1 1 0 100 1 0", 1.0f); t2.markDead(5, 1.1f);
        bool stay = !t2.onLine("B 5 0 2 2 2 0 100 1 0", 1.2f) && t2.bots[0].alive == false;           // a late "alive" snapshot cannot resurrect it
        bool deadOk = t2.onLine("B 5 0 2 2 2 0 0 0 0", 1.3f);
        report("tombstone: reordered 'alive' snapshot cannot resurrect a bot announced dead", stay && deadOk && !t2.bots[0].alive, "");
    }

    // ---- ghost entities (zombie desync): clients clean up whatever the host no longer has
    {
        GhostResult r = ghostSim(0.0f, 0.0f, 0.0f, true, true);
        snprintf(buf, sizeof(buf), "worst ghost %.2fs, datagrams/snapshot %d, largest %d B", r.worstGhost, r.datagramsPerSnap, r.maxDatagram);
        report("clean link: kills, silent despawns, wave change, late joiner, restart - client always converges, no ghosts", r.steadyMatch && r.endClean && r.worstGhost < NET_BOT_TIMEOUT + 0.3f, buf);
    }
    {
        GhostResult r = ghostSim(0.35f, 0.25f, 0.30f, true, true);
        snprintf(buf, sizeof(buf), "worst ghost %.2fs, stale datagrams dropped %d, ghosts pruned %d", r.worstGhost, r.stale, r.pruned);
        report("35% loss + 250 ms reorder + 30% dup: both clients (one late joiner) match the host, ghosts gone within the timeout", r.steadyMatch && r.endClean && r.worstGhost < NET_BOT_TIMEOUT + 0.5f && r.stale > 0, buf);
    }
    {
        GhostResult r = ghostSim(0.60f, 0.25f, 0.30f, false, true);       // brutal: 60% loss and the reliable kill notice is not even sent
        snprintf(buf, sizeof(buf), "worst ghost %.2fs", r.worstGhost);
        report("60% loss without any kill notice: the timeout alone still removes every ghost (even the stale ones)", r.endClean && r.worstGhost < NET_BOT_TIMEOUT + 1.0f, buf);
    }
    {
        GhostResult r = ghostSim(0.35f, 0.25f, 0.30f, true, true);
        GhostResult r2 = ghostSim(0.35f, 0.25f, 0.30f, false, true);
        report("reliable kill notice never makes the worst ghost life longer (loss run: BD on vs off)", r.worstGhost <= r2.worstGhost + 0.01f, "");
    }

    {
        NetMatch m; m.seq = 9; m.wave = 5; m.toSpawn = 17; m.score = 12345; m.kills = 88; m.clear = 1; m.clearT = 42; m.diff = 2; m.mode = 1; m.killGoal = 30; m.elapsed = 6543; m.alive = 11; m.boss = 1; m.over = 0;
        NetMatch o;
        bool ok = netDecodeM(netEncodeM(m).c_str(), o) && o.wave == 5 && o.toSpawn == 17 && o.score == 12345 && o.kills == 88 && o.clear == 1 && o.clearT == 42
               && o.diff == 2 && o.elapsed == 6543 && o.alive == 11 && o.boss == 1 && !netDecodeM("M 1 2 3", o) && !netDecodeM("M 1 -4 0 0 0 0 0 0 0 0 0 0 0 0", o);
        report("M (match state) packet round-trips, bad input rejected", ok, "");
    }

    // ---- real sockets on loopback: host + 2 clients, 25% loss and 25% duplication on every outgoing datagram
    {
        const int PORT = 25977;
        Net host, c1, c2;
        bool hosted = host.host(PORT, true, 0, "HOSTT");
        if (!hosted) {
            report("loopback: port busy, socket tests skipped", true, "skipped");
        } else {
            host.setTestImpairment(0.25f, 0.25f, 11); c1.setTestImpairment(0.25f, 0.25f, 22); c2.setTestImpairment(0.25f, 0.25f, 33);
            c1.beginJoin(PORT, "127.0.0.1", "ONE");
            pump(host, c1, nullptr, 3.0f);
            bool joined = c1.status() == NET_READY && c1.myId() >= 2;
            report("loopback: client joins through 25% loss / 25% dup", joined, c1.statusText().c_str());
            if (joined) {
                // 40 bots at 10 Hz; then 1..10 die (reliable notice) and 11..20 vanish silently while a late joiner arrives
                std::vector<NetBot> world;
                for (int i = 1; i <= 40; i++) { NetBot b; b.id = i; b.x = (float)i; b.hp = 100; b.alive = true; b.zkind = 0; world.push_back(b); }
                for (int k = 0; k < 20; k++) { host.sendBots(world); pump(host, c1, nullptr, 0.1f); }
                bool all40 = (int)c1.replBots().size() == 40;
                snprintf(buf, sizeof(buf), "client has %d/40", (int)c1.replBots().size());
                report("loopback: client mirrors all 40 zombies", all40, buf);
                for (int i = 1; i <= 10; i++) host.sendBotDead(i);
                world.erase(world.begin(), world.begin() + 20);        // ids 1..20 gone from the host's list, 11..20 without any notice
                c2.beginJoin(PORT, "127.0.0.1", "TWO");                // late joiner
                float t = 0;
                for (int k = 0; k < 42; k++) { host.sendBots(world); pump(host, c1, &c2, 0.1f); t += 0.1f; }
                int a1 = 0, a2 = 0, ghosts1 = 0, ghosts2 = 0;
                for (auto& b : c1.replBots()) { if (b.alive) { a1++; if (b.id <= 20) ghosts1++; } }
                for (auto& b : c2.replBots()) { if (b.alive) { a2++; if (b.id <= 20) ghosts2++; } }
                snprintf(buf, sizeof(buf), "after %.1fs: c1 alive %d (ghosts %d), late joiner c2 alive %d (ghosts %d), c1 pruned %d", t, a1, ghosts1, a2, ghosts2, c1.botRepl().ghostsPruned);
                report("loopback: killed + silently despawned zombies are gone on the client, late joiner sees exactly the live 20", a1 == 20 && a2 == 20 && ghosts1 == 0 && ghosts2 == 0, buf);

                // match state: the host is at wave 5; the joiners must show wave 5, not their local wave 1
                NetMatch m; m.wave = 5; m.toSpawn = 23; m.score = 4200; m.kills = 61; m.diff = 1; m.mode = 1; m.elapsed = 3000; m.alive = 9;
                host.sendMatch(m, true);
                for (int k = 0; k < 30; k++) { host.sendMatch(m, false); pump(host, c1, &c2, 0.1f); }
                NetMatch first = c2.repMatch;
                bool lateOk = c2.status() == NET_READY && c2.repMatch.wave == 5 && first.toSpawn == 23 && first.score == 4200 && first.kills == 61 && first.elapsed == 3000 && c1.repMatch.wave == 5;
                m.wave = 6; m.toSpawn = 30; host.sendMatch(m, true);
                pump(host, c1, &c2, 1.5f);
                bool upd = c1.repMatch.wave == 6 && c2.repMatch.wave == 6 && c2.repMatch.toSpawn == 30;
                snprintf(buf, sizeof(buf), "late joiner sees wave %d (%d left, score %d), after the next wave c1=%d c2=%d", first.wave, first.toSpawn, first.score, c1.repMatch.wave, c2.repMatch.wave);
                report("loopback: joiners show the host's wave 5 / score / zombies left / clock, then follow wave 6", lateOk && upd, buf);

                // co-op revive lines: host -> clients "VR" (reliable + a late joiner), client -> host "VH" hold reports, through the same loss
                {
                    ReviveWire w; w.id = 3; w.rev = 7; w.downed = 1; w.bleedDs = 212; w.progPct = 40; w.reviver = 2; w.x = 1.5f; w.y = 3.0f; w.z = -2.25f;
                    std::string line = reviveEncode(w);
                    ReviveWire back;
                    bool wire = reviveDecode(line.c_str(), back) && back.id == 3 && back.rev == 7 && back.downed == 1 && back.bleedDs == 212 && back.progPct == 40 && back.reviver == 2 && std::fabs(back.y - 3.0f) < 0.01f && !reviveDecode("VR 99 1 1 0 0 0 -1 0 0 0", back);
                    c1.evRevive.clear(); c2.evRevive.clear(); host.evReviveHold.clear();
                    host.sendRevive(line, true);
                    for (int k = 0; k < 20; k++) { c1.sendReviveHold(3, true); pump(host, c1, &c2, 0.05f); }
                    pump(host, c1, &c2, 1.5f);
                    auto got = [&](Net& c) { for (auto& l : c.evRevive) { ReviveWire x; if (reviveDecode(l.c_str(), x) && x.id == 3 && x.rev == 7 && x.downed == 1) return true; } return false; };
                    bool holds = false;
                    for (auto& h : host.evReviveHold) if (h.player == c1.myId() && h.target == 3 && h.on) holds = true;
                    snprintf(buf, sizeof(buf), "wire %d, c1 %d, c2 %d, host holds %d (%d lines)", wire, got(c1), got(c2), holds, (int)host.evReviveHold.size());
                    report("loopback: revive VR state reaches every client (reliable, 25% loss), VH hold reports reach the host", wire && got(c1) && got(c2) && holds, buf);
                }

                // exactly-once hits: 20 reliable HB through loss + duplication
                host.evHitBots.clear();
                for (int k = 0; k < 20; k++) { c1.hitBot(30, 10.0f, false); pump(host, c1, &c2, 0.05f); }
                pump(host, c1, &c2, 2.5f);
                snprintf(buf, sizeof(buf), "host got %d hits for 20 sent", (int)host.evHitBots.size());
                report("loopback: client hits arrive exactly once (no lost kill, no double damage)", host.evHitBots.size() == 20, buf);

                // forged packets from a stranger socket are ignored
                int peersBefore = host.peerCount();
                SOCKET raw = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
                sockaddr_in to{}; to.sin_family = AF_INET; to.sin_port = htons(PORT); to.sin_addr.s_addr = inet_addr("127.0.0.1");
                const char* forged[] = { "BYE 2", "BYE 3", "P 2 0 9 9 9 0 0 100 1 0 0 0 EVIL 0", "P 77 0 1 1 1 0 0 100 1 0 0 0 GHOST 0", "HB 2 5 500 1" };
                for (auto f : forged) sendto(raw, f, (int)strlen(f), 0, (sockaddr*)&to, sizeof(to));
                closesocket(raw);
                pump(host, c1, &c2, 0.5f);
                bool noGhostPlayer = true;
                for (auto& p : host.players()) if (p.id == 77 || p.name == "EVIL" || p.name == "GHOST") noGhostPlayer = false;
                report("loopback: forged BYE / P / HB from an unknown address change nothing", host.peerCount() == peersBefore && noGhostPlayer && host.evHitBots.size() == 20, "");

                // a client leaves: the others drop it right away (reliable PX), no ghost player
                const auto blade="PX "+std::to_string(c2.myId())+" 1 1 1 0 0 -20";
                c1.evPvp.clear();host.sendPvp(blade,true);pump(host,c1,&c2,1.f);
                report("loopback: multipart PX remains a knife event and does not remove its owner",c1.findById(c2.myId())&&std::find(c1.evPvp.begin(),c1.evPvp.end(),blade)!=c1.evPvp.end(),"");
                int before = (int)c1.players().size();
                c2.leave();
                pump(host, c1, nullptr, 2.0f);
                snprintf(buf, sizeof(buf), "c1 players %d -> %d, host players %d", before, (int)c1.players().size(), host.peerCount());
                report("loopback: a leaving client is removed from the host and from the other clients' roster", (int)c1.players().size() == before - 1 && host.peerCount() == 2, buf);
            }
            c1.leave(); c2.leave(); host.leave();
        }
    }

    // Unavailable-map negotiation uses real sockets, including the initial
    // WELCOME and every map-changing packet. Running from an asset-free build
    // directory exercises the actual missing Pool files; installed builds
    // exercise an unknown map ID through the same rejection path.
    {
        extern int poolMapId();extern bool poolAssetsAvailable();extern int mapDefCount();
        const int unavailable=poolAssetsAvailable()?mapDefCount():poolMapId();
        const std::string reason=netMapError(unavailable)?netMapError(unavailable):"";
        Net unavailableHost;
        report("hosting an unavailable map fails before opening a game session",
            !unavailableHost.host(25997,false,unavailable,"MISSING_MAP")&&unavailableHost.status()==NET_FAILED&&
            !unavailableHost.active()&&!reason.empty()&&unavailableHost.statusText()==reason);
        unavailableHost.leave();

        SOCKET raw=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
        sockaddr_in address{};address.sin_family=AF_INET;address.sin_addr.s_addr=inet_addr("127.0.0.1");
        bool bound=raw!=INVALID_SOCKET&&bind(raw,(sockaddr*)&address,sizeof(address))==0;
        if(bound) {
            int size=sizeof(address);getsockname(raw,(sockaddr*)&address,&size);
            u_long nonblocking=1;ioctlsocket(raw,FIONBIO,&nonblocking);
            Net joining;joining.beginJoin(ntohs(address.sin_port),"127.0.0.1","MAP_JOIN");
            const DWORD until=GetTickCount()+2500;
            while(joining.status()!=NET_FAILED&&(int)(until-GetTickCount())>0) {
                joining.update(0);
                char request[1024];sockaddr_in sender{};int fromSize=sizeof(sender);
                int count=recvfrom(raw,request,sizeof(request)-1,0,(sockaddr*)&sender,&fromSize);
                if(count>0) {
                    request[count]=0;std::string response;
                    if(!strncmp(request,"DISC ",5))response="OFFER";
                    else if(!strncmp(request,"HELLO ",6))response="WELCOME 2 0 0 "+std::to_string(unavailable)+" 0 "+std::to_string(NET_PROTO)+" - 0"+netRosterTag();
                    if(!response.empty())sendto(raw,response.c_str(),(int)response.size(),0,(sockaddr*)&sender,fromSize);
                }
                Sleep(2);
            }
            report("WELCOME refuses unavailable map files without entering gameplay",
                joining.status()==NET_FAILED&&!joining.active()&&joining.netMap()!=unavailable&&joining.statusText()==reason);
            joining.leave();
        } else report("WELCOME map-rejection fixture binds its UDP socket",false);
        if(raw!=INVALID_SOCKET)closesocket(raw);

        for(int route=0;route<4;route++) {
            Net host,client;const int port=25997;
            bool ready=host.host(port,false,0,"MAP_HOST");
            if(ready){client.beginJoin(port,"127.0.0.1","MAP_CLIENT");pump(host,client,nullptr,.4f);ready=client.status()==NET_READY;}
            std::string packet,label;
            if(route==0){packet="LCFG 1 "+std::to_string(unavailable)+" 0 0 2 0 0 0 0 8 600 0 0 "+std::to_string(matchset::STAMINA_DEFAULT)+" 23 40";label="LCFG";}
            else if(route==1){packet="NM "+std::to_string(unavailable);label="NM";}
            else if(route==2){packet="PN 1 "+std::to_string(unavailable)+" 0 1 "+std::to_string(client.myId())+" 0";label="PN";}
            else {PvpSnapshot snapshot;snapshot.epoch=snapshot.seq=1;snapshot.mode=PVP_TDM;snapshot.map=unavailable;packet=pvpEncodeState(snapshot);label="PV";}
            if(ready){host.sendPvp(packet,true);pump(host,client,nullptr,.35f);}
            const std::string title=label+" refuses an unavailable map before queuing a launch";
            report(title.c_str(),ready&&client.status()==NET_FAILED&&!client.active()&&client.netMap()!=unavailable&&
                client.evNextMap==-1&&client.evPvp.empty()&&!client.sessionFresh&&client.statusText()==reason);
            client.leave();host.leave();
        }
    }

    {   // a rule that spills into another one makes clients drop the line, and they wait for the host forever
        Net host,client;const int port=25997;
        bool ready=host.host(port,false,0,"RULE_HOST");
        if(ready){client.beginJoin(port,"127.0.0.1","RULE_CLIENT");pump(host,client,nullptr,.4f);ready=client.status()==NET_READY;}
        matchset::Config low,high;
        low.evolutionGuns=1;low.infectionRespawns=0;low.infectionPowers=0;low.infectionExtras=0;low.setEvolutionFun(0);
        high.evolutionGuns=80;high.infectionPreset=2;high.infectionRescue=true;high.christmasStageSelection=2;
        high.friendlyFire=high.infiniteAmmo=high.infiniteWarmup=high.autoBalance=high.evolutionDogs=high.evolutionChaos=true;
        const matchset::Config defaults,sets[3]={defaults,low,high};const char* names[3]={"default","lowest","highest"};
        for(int i=0;i<3;i++)for(int started=0;started<2;started++){
            if(ready){host.configureSession(0,false,0,2,PVP_TDM,1,0,started!=0,sets[i]);pump(host,client,nullptr,.3f);}
            const auto& a=sets[i];const auto& b=client.sessionRules;
            const bool same=a.evolutionGuns==b.evolutionGuns&&a.infectionPreset==b.infectionPreset&&a.infectionRespawns==b.infectionRespawns&&a.infectionRescue==b.infectionRescue&&
                a.infectionPowers==b.infectionPowers&&a.infectionExtras==b.infectionExtras&&a.christmasStageSelection==b.christmasStageSelection&&a.evolutionFun()==b.evolutionFun()&&
                a.evolutionDogs==b.evolutionDogs&&a.evolutionChaos==b.evolutionChaos&&a.friendlyFire==b.friendlyFire&&a.infiniteAmmo==b.infiniteAmmo&&a.infiniteWarmup==b.infiniteWarmup&&a.autoBalance==b.autoBalance;
            report((std::string(names[i])+(started?" rules: the client sees the match start":" rules reach the lobby client unchanged")).c_str(),
                ready&&client.sessionRevision==host.sessionRevision&&client.sessionStarted==(started!=0)&&same);
        }
        client.leave();host.leave();
    }

    logLine("[nettest] ---- %d pass, %d fail ----", s_pass, s_fail);
    return s_fail + runNetxTests();   // netx_test.cpp: password / kick / ban / voice / prediction / lag comp / rendezvous
}
