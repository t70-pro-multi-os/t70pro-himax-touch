// Native macOS test against the actual DriverKit digitizer layout. No UI input.
#include <IOKit/IOTypes.h>
#include <IOHIDDigitizerStructs.h>
#include <cassert>
#include <initializer_list>
#include <cstdio>
#include <cstring>
#include "T70Panel.h"
#include "T70Digitizer.hpp"

struct Packet {
    uint8_t data[68];
    unsigned length;
    explicit Packet(unsigned n=56) : data{}, length(n) {
        memset(data, 0xff, 40);
    }
    void point(unsigned slot, unsigned x, unsigned y) {
        assert(slot < T70_SLOTS);
        uint8_t *c = data + 4*slot;
        c[0] = x >> 8; c[1] = x; c[2] = y >> 8; c[3] = y;
        data[40+slot] = 84;
        data[52]++;
    }
    void seal() {
        unsigned sum = 0;
        for (unsigned i=0; i+1<length; ++i) sum += data[i];
        data[length-1] = static_cast<uint8_t>(0u-sum);
    }
};

// Exercise the production MI controller's combined-transfer path with
// simulated register I/O. No MMIO addresses or hardware are mapped.
struct Bus {
    alignas(64) uint8_t memory[T70_DMA_SIZE]{};
    MI_CONTROLLER controller{};
    uint32_t regs[2][64]{};
    uint64_t micros = 0;
    unsigned reads = 0, writes = 0, starts = 0;
    bool owned = true, pending = true, stuck = false, nack = false;
    Packet packet;

    static MI_U32 read(void *ctx, unsigned region, unsigned offset, unsigned width) {
        Bus& bus = *static_cast<Bus*>(ctx);
        assert(region < 2 && offset < 256 && width == 4 && !(offset%4));
        bus.reads++;
        return bus.regs[region][offset/4];
    }
    static void write(void *ctx, unsigned region, unsigned offset, unsigned width, MI_U32 v) {
        Bus& b = *static_cast<Bus*>(ctx);
        assert(region < 2 && offset < 256 && width == 4 && !(offset%4));
        ++b.writes;
        if (!region && offset == 0x0c) {
            b.regs[0][offset/4] &= ~v;
            return;
        }
        b.regs[region][offset/4] = v;
        if (!region && offset == 0x24 && v == 1) {
            ++b.starts;
            assert(b.regs[0][0x94/4] == 0x90);
            assert(b.regs[0][0x14/4] == 1 && b.regs[0][0x44/4] == b.packet.length);
            assert(b.regs[0][0x18/4] == 2 && (b.regs[0][0x10/4]&0x12) == 0x12);
            assert(b.regs[1][0x1c/4] == 0x10000 && b.regs[1][0x20/4] == 0x10040);
            assert(b.regs[1][0x24/4] == 1 && b.regs[1][0x28/4] == b.packet.length);
            assert(b.memory[0] == 0x30);
            memcpy(b.memory+T70_RX_OFFSET, b.packet.data, b.packet.length);
            b.regs[1][0x08/4] = b.stuck ? 1 : 0;
            b.regs[0][0x24/4] = 0;
            b.regs[0][0x0c/4] = b.nack ? 4 : 1;
        }
    }
    T70Panel setup() {
        controller.Ready = controller.DmaSafe = 1;
        controller.RequestedHz = controller.Timing.ActualHz = 400000;
        controller.Io = {this, read, write,
            [](void *p) -> MI_U64 { return static_cast<Bus*>(p)->micros; },
            [](void *p, unsigned us) { static_cast<Bus*>(p)->micros += us; },
            [](void *) {}, nullptr, nullptr};
        return {&controller, memory, 0x10000, sizeof memory, 56, 270,
                {1,0x48,9,1},this,
                [](void *p) -> int { return static_cast<Bus*>(p)->owned; },
                [](void *p) -> int { return static_cast<Bus*>(p)->pending; }};
    }
};

struct Capture {
    IOHIDDigitizerTouchData points[T70_SLOTS]{};
    uint64_t time = 0;
    unsigned count = 0, calls = 0;
    bool accept = true;
    bool operator()(uint64_t when, IOHIDDigitizerTouchData *data, unsigned n) {
        assert(n && n <= T70_SLOTS);
        time = when; count = n; ++calls;
        memcpy(points,data,n*sizeof(*data));
        return accept;
    }
};

static void testDescriptor()
{
    unsigned id=0, count=0, size=0, page=0, usage=0, depth=0;
    unsigned inputBits=0, featureBits=0, fingers=0;
    for (unsigned i=0; i<T70DescriptorBytes; ) {
        unsigned b=T70Descriptor[i++], width=b&3, v=0;
        if (width == 3) width=4;
        assert(i+width <= T70DescriptorBytes);
        for (unsigned j=0; j<width; ++j) v |= unsigned(T70Descriptor[i++]) << (8*j);
        switch (b & 0xfc) {
        case 0x04: page=v; break;
        case 0x08: usage=v; break;
        case 0x84: id=v; break;
        case 0x74: size=v; break;
        case 0x94: count=v; break;
        case 0xa0:
            assert(page==13);
            if (!depth) assert(v==1 && usage==4);
            else { assert(depth==1 && v==2 && usage==0x22); ++fingers; }
            ++depth;
            break;
        case 0xc0: assert(depth>0); --depth; break;
        case 0x80:
            assert(id==1 && count && size && depth);
            if (depth==1) assert(page==13 && usage==0x54);
            inputBits+=size*count;
            break;
        case 0xb0:
            assert(page==13 && id==2 && usage==0x55 && depth==1);
            featureBits+=size*count;
            break;
        }
    }
    assert(!depth && fingers==10 && inputBits+8==sizeof(T70Report)*8);
    assert(featureBits==8 && T70ContactMax[0]==2 && T70ContactMax[1]==10);
}

static void testGeometry()
{
    for (unsigned turn=0;turn<4;turn++) {
        for (unsigned corner=0;corner<4;corner++) {
            Packet p;
            unsigned a=corner&1, b=corner>>1;
            p.point(7,a*1400,b*2240);
            p.seal();
            T70Frame f{};
            assert(T70Decode(p.data,56,90*turn,&f));
            for (unsigned t=0;t<turn;t++) { unsigned next=1-b; b=a; a=next; }
            assert(f.slot[7].down && f.slot[7].x==a*T70_UNIT && f.slot[7].y==b*T70_UNIT);
        }
    }
    Packet p;
    p.point(0,1401,200); p.point(6,700,1120); p.point(5,1300,2241);
    p.seal();
    T70Frame f{};
    assert(T70Decode(p.data,56,0,&f));
    assert(!f.slot[0].down && !f.slot[5].down && f.slot[6].x==8192 && f.slot[6].y==8192);
    assert(!T70Decode(p.data,55,0,&f) && !T70Decode(p.data,56,42,&f));
    uint8_t zeros[68]{};
    assert(!T70Decode(zeros,56,0,&f) && !T70Decode(zeros,68,0,&f));
    p.data[52]=0x31; p.seal();
    assert(!T70Decode(p.data,56,0,&f));
}

static void testContacts()
{
    T70Digitizer service;
    T70Frame prior{};
    unsigned previous = 0;
    Capture capture;
    auto sink = [&](auto... args){ return capture(args...); };
    // Odd stride traverses all 1024 contact subsets, including every lift.
    for (unsigned tick=1;tick<=1024;tick++) {
        const unsigned mask=(tick*593u)&1023u;
        Packet packet(tick&1 ? 56 : 68);
        for (unsigned i=0;i<10;i++) {
            if (mask&(1u<<i)) packet.point(i, (tick+i)%1401, (2*tick+i)%2241);
        }
        packet.seal();
        T70Frame now{};
        assert(T70Decode(packet.data,packet.length,270,&now));
        T70Report report{};
        assert(T70Encode(&prior,&now,&report)==1);
        unsigned skip=tick%2;
        assert(service.receive(tick,report.bytes+skip,T70_SIZE-skip,1,sink));
        assert(capture.calls==tick && capture.time==tick);
        assert(capture.count==unsigned(__builtin_popcount(previous | mask)));
        unsigned index=0;
        for (unsigned i=0;i<10;i++) {
            if (!((mask|previous)&(1u<<i))) continue;
            bool active=(mask&(1u<<i))!=0, was=(previous&(1u<<i))!=0;
            auto& t=capture.points[index++];
            const auto& pos=active?now.slot[i]:prior.slot[i];
            assert(t.identifier==i+1 && t.touch==active && t.inRange==active && t.touchValid);
            assert(t.touchChanged==(active!=was) && t.rangeChanged==t.touchChanged);
            assert(t.positionChanged==active && t.x==pos.x*4 && t.y==pos.y*4);
        }
        previous=mask;
        prior=now;
    }
    T70Report report{};
    assert(T70Encode(&prior,&prior,&report)==0);
    assert(capture.calls==1024);
}

static void testBus()
{
    Bus b;
    T70Panel p=b.setup();
    T70Frame f{};
    b.owned=false;
    assert(T70Read(&p,&f)==T70Unavailable);
    b.owned=true;
    p.handoff.irq=8;
    assert(T70Read(&p,&f)==T70Unavailable);
    p.handoff.irq=9;
    p.dmaAddress=UINT64_C(1)<<36;
    assert(T70Read(&p,&f)==T70Unavailable);
    p.dmaAddress=0x10000;
    b.pending=false;
    assert(T70Read(&p,&f)==T70Idle);
    assert(!b.reads && !b.writes);
    b.pending=true;
    b.packet.point(9,0,0); b.packet.seal();
    assert(T70Read(&p,&f)==T70ReadOK && f.slot[9].down && f.slot[9].y==16384);
    T70Frame first=f;
    b.packet.data[42]^=1;
    assert(T70Read(&p,&f)==T70InvalidReport && !memcmp(&f,&first,sizeof(f)));
    p.length=68; b.packet=Packet(68); b.packet.data[56]=4; b.packet.seal();
    assert(T70Read(&p,&f)==T70ReadOK && !f.slot[9].down);
    b.packet.data[58]^=2;
    assert(T70Read(&p,&f)==T70InvalidReport);
    b.nack=true;
    assert(T70Read(&p,&f)==T70BusError && b.starts==5);
    b.nack=false; b.stuck=true;
    assert(T70Read(&p,&f)==T70UnsafeDMA && !b.controller.DmaSafe);
    unsigned calls=b.writes;
    assert(T70Read(&p,&f)==T70Unavailable && b.writes==calls && b.starts==6);
}

static void testService()
{
    T70Digitizer service;
    T70Frame empty{}, two{};
    two.slot[1]={0,16384,1}; two.slot[9]={100,400,1};
    T70Report r{};
    assert(T70Encode(&empty,&two,&r)==1);
    Capture capture;
    auto sink = [&](auto... args){return capture(args...);};
    for (unsigned n=0;n<sizeof(r)-1;n++) assert(!service.receive(1,r.bytes,n,1,sink));
    assert(!service.receive(1,r.bytes,sizeof(r),2,sink));
    assert(!service.receive(1,nullptr,sizeof(r),1,sink));
    for (unsigned n: {0u,1u,2u,3u,5u,9u,15u}) {
        auto bad=r;
        bad.bytes[n]=n==9?2:0xff;
        assert(!service.receive(1,bad.bytes,sizeof(bad),1,sink));
    }
    assert(capture.calls==0);
    capture.accept=false;
    assert(!service.receive(2,r.bytes,sizeof(r),1,sink));
    capture.accept=true;
    assert(service.receive(3,r.bytes,sizeof(r),1,sink));
    assert(capture.count==2 && capture.points[0].touchChanged && capture.points[0].y==65536);
    assert(service.receive(4,r.bytes,sizeof(r),1,sink) && capture.calls==2);
    assert(!service.send(3,empty,sink) && capture.calls==2);
    T70Frame pinch=two;
    pinch.slot[9].x=200;
    assert(service.send(5,pinch,sink) && capture.count==2);
    assert(!capture.points[0].positionChanged && !capture.points[0].touchChanged);
    assert(capture.points[1].positionChanged && !capture.points[1].touchChanged);
    assert(service.send(6,empty,sink) && capture.count==2 && !capture.points[1].touch);
    assert(capture.points[1].x==800 && capture.points[1].touchChanged);
    assert(service.send(7,empty,sink) && capture.calls==4);
}

static void testPinch()
{
    Bus b;
    T70Panel p=b.setup();
    T70Digitizer service;
    Capture cap;
    T70Frame prior{};
    auto sample = [&](uint64_t time, unsigned low, unsigned high, unsigned fingers) {
        b.packet=Packet();
        if (fingers) b.packet.point(0,700,low);
        if (fingers==2) b.packet.point(8,700,high);
        b.packet.seal();
        T70Frame now{};
        assert(T70Read(&p,&now)==T70ReadOK);
        T70Report report{};
        assert(T70Encode(&prior,&now,&report)==1);
        assert(service.receive(time,report.bytes,sizeof(report),1,
            [&](auto... args){return cap(args...);}));
        prior=now;
    };
    sample(100,560,1680,2);
    assert(cap.count==2 && cap.points[0].x==16384 && cap.points[1].x==49152);
    assert(cap.points[0].y==32768 && cap.points[1].y==32768);
    sample(200,840,1400,2);
    assert(cap.points[1].x-cap.points[0].x==16384 && cap.time==200);
    assert(cap.points[0].positionChanged && cap.points[1].positionChanged);
    sample(300,840,0,1);
    assert(!cap.points[0].positionChanged && cap.points[0].touch);
    assert(!cap.points[1].touch && cap.points[1].identifier==9 && cap.points[1].x==40960);
    sample(400,0,0,0);
    assert(cap.calls==4 && cap.count==1 && !cap.points[0].touch && cap.points[0].x==24576);
}

int main()
{
    assert(T70ValidUUID("ab001122-aabb-ccdd-eeff-0123456789AB"));
    assert(!T70ValidUUID("00000000-0000-0000-0000-000000000000"));
    assert(!T70ValidUUID(nullptr) && !T70ValidUUID("bad"));
    testDescriptor();
    testGeometry();
    testBus();
    testContacts();
    testService();
    testPinch();
    puts("PASS: HX83132 56/68, simulated MediaTek I2C DMA, HID descriptor, 16 corners, 1024 contact sets, pinch sequence, motion/lift, malformed reports and dispatch failure");
}
