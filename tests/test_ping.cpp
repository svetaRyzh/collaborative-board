#include "../protocol/ping.hpp"
#include <iostream>

int main(){
    const auto packet = latency::SerializePing(7, 1000);

    const std::vector<std::uint8_t> expected = {
        0x03,                                           //ping
        0x00, 0x07,                                     //number 7
        0x00, 0x08,                                     //data size 8
        0x00, 0x02,                                     //version 2
        0x00,                                           //requiresAck
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x03, 0xE8  //time 1000
    };

    if (packet != expected){
        std::cerr << "FAIL: unexpected PING format\n";
        return 1;
    }
    const auto parsed = latency::ParsePing(packet);
    if (!parsed || parsed->sequenceNumber != 7 || parsed->clientSendTimeUs != 1000){
        std::cerr << "FAIL: could not recover PING fields\n";
        return 1;
    }
    std::cout << "PASS: recovered sequence 7 and time 1000 us\n";

    auto wrongType = packet;
    wrongType[0] = 4;

    auto wrongSize = packet;
    wrongSize[4] = 7;

    auto wrongVersion = packet;
    wrongVersion[6] = 1;
    auto wrongFlag = packet;
    wrongFlag[7] = 1;

    auto truncated = packet;
    truncated.pop_back();

    if (latency::ParsePing(wrongType) || latency::ParsePing(wrongSize) ||
        latency::ParsePing(wrongVersion) || latency::ParsePing(truncated) || latency::ParsePing(wrongFlag)){
        std::cerr << "FAIL: invalid PING was accepted\n";
        return 1;
    }
    std::cout << "PASS: PING #7 matches all 16 expected bytes\n";
    return 0;
}