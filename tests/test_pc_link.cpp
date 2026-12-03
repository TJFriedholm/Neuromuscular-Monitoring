#include "unity.h"
#include "verification/pc_link.hpp"
using namespace verification::pc;
void setUp(){}void tearDown(){}
const std::string nonce(32,'a');
static void test_wire_crc_and_corruption(){
    TEST_ASSERT_EQUAL_HEX32(0xcbf43926,crc32("123456789",9));
    Frame original{"DATA",nonce,std::string("x\0\n",3),42},decoded;
    auto line=encode(original);TEST_ASSERT_TRUE(decode(line,decoded));TEST_ASSERT_EQUAL(42,decoded.sequence);TEST_ASSERT_TRUE(original.payload==decoded.payload);
    TEST_ASSERT_EQUAL_STRING("@NMT1|DATA|aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa|42|78000a|fb4cbb17\n",line.c_str());
    line[10]^=1;TEST_ASSERT_FALSE(decode(line,decoded));TEST_ASSERT_FALSE(decode(std::string(2000,'x'),decoded));
    TEST_ASSERT_EQUAL_HEX32(crc32("123456789",9),crc32("56789",5,crc32("1234",4)));
}
static void test_three_way_proof_and_fresh_lease(){
    Link link;TEST_ASSERT_FALSE(link.ready(0));TEST_ASSERT_TRUE(link.hello({"HELLO",nonce,"1",0},100));
    TEST_ASSERT_FALSE(link.arm("bad",100));TEST_ASSERT_TRUE(link.accept({"CONFIG",nonce,"",1}));
    TEST_ASSERT_TRUE(link.configure("unit_run|1|0.01|1|fixture_ids"));TEST_ASSERT_FALSE(link.ready(100));
    TEST_ASSERT_TRUE(link.arm(link.proof(),100));TEST_ASSERT_TRUE(link.can_run(5099));TEST_ASSERT_FALSE(link.ready(5100));
    link.ping(5100);TEST_ASSERT_FALSE(link.ready(5100));TEST_ASSERT_TRUE(link.arm(link.proof(),5100));link.consume();TEST_ASSERT_FALSE(link.can_run(5100));TEST_ASSERT_TRUE(link.ready(5100));
    link.drop();TEST_ASSERT_FALSE(link.ready(5100));
}
static void test_session_sequence_and_replay(){
    Link link;TEST_ASSERT_TRUE(link.hello({"HELLO",nonce,"1",0},0));
    TEST_ASSERT_FALSE(link.accept({"PING",std::string(32,'b'),"",1}));TEST_ASSERT_FALSE(link.accept({"PING",nonce,"",2}));
    TEST_ASSERT_TRUE(link.accept({"PING",nonce,"",1}));TEST_ASSERT_FALSE(link.accept({"PING",nonce,"",1}));
}
static void test_configuration_is_mandatory_and_not_a_default(){
    Config c;
    for(auto p:{"r|1|.01|0|ids","r|nan|.01|1|ids","r|0|.01|1|ids","r|1|-1|1|ids","r|1|.01|1|   ","r|1|.01|1|ids\n"})TEST_ASSERT_FALSE(configuration(p,c));
    TEST_ASSERT_TRUE(configuration("r|1.001|0|1|scope_42,meter_7",c));TEST_ASSERT_FLOAT_WITHIN(.000001,1.001,c.reference);
}
static void test_device_completion_is_not_host_save(){
    Link link;link.hello({"HELLO",nonce,"1",0},0);TEST_ASSERT_FALSE(link.host_saved());TEST_ASSERT_FALSE(link.saved("123:cbf43926"));
    link.transferred(123,0xcbf43926);TEST_ASSERT_FALSE(link.host_saved());TEST_ASSERT_FALSE(link.saved("122:cbf43926"));
    TEST_ASSERT_TRUE(link.saved("123:cbf43926"));TEST_ASSERT_TRUE(link.host_saved());
    link.hello({"HELLO",std::string(32,'b'),"1",0},0);TEST_ASSERT_FALSE(link.host_saved());
}
static void test_only_test14_has_a_workflow(){for(int n=12;n<=32;++n){auto& t=test_info(n);TEST_ASSERT_EQUAL(n,t.number);TEST_ASSERT_EQUAL(n==14,t.implemented);TEST_ASSERT_NOT_NULL(t.readiness);}}
static void test_check_session_cannot_configure_arm_run_or_export(){
    for(auto verb:{"CONFIG","READY","RUN","EXPORT","SAVED","PING","FAIL","STOP"}){
        Link link;TEST_ASSERT_TRUE(link.hello({"HELLO",nonce,"CHECK1",0},100));
        TEST_ASSERT_TRUE(link.check_only());TEST_ASSERT_FALSE(link.configure("real|1|.01|1|actual_ids"));
        TEST_ASSERT_FALSE(link.arm(link.proof(),100));
        TEST_ASSERT_EQUAL(static_cast<int>(CheckReply::Rejected),static_cast<int>(link.check_frame({verb,nonce,"14",1},101)));
        TEST_ASSERT_FALSE(link.ready(101));TEST_ASSERT_FALSE(link.can_run(101));TEST_ASSERT_TRUE(link.config().canonical.empty());
        TEST_ASSERT_FALSE(link.connected(101));TEST_ASSERT_TRUE(link.check_only());
    }
}
static void test_check_challenge_close_expiry_and_replay(){
    Link link;link.hello({"HELLO",nonce,"CHECK1",0},100);
    TEST_ASSERT_FALSE(link.connected(100));
    TEST_ASSERT_EQUAL(static_cast<int>(CheckReply::Probe),static_cast<int>(link.check_frame({"CHECK",nonce,std::string(32,'b'),1},101)));
    TEST_ASSERT_TRUE(link.connected(101));TEST_ASSERT_FALSE(link.can_run(101));
    TEST_ASSERT_FALSE(link.connected(5101));TEST_ASSERT_FALSE(link.check(std::string(32,'b'),5101));
    link.hello({"HELLO",nonce,"CHECK1",0},100);
    TEST_ASSERT_EQUAL(static_cast<int>(CheckReply::Probe),static_cast<int>(link.check_frame({"CHECK",nonce,std::string(32,'b'),1},101)));
    TEST_ASSERT_EQUAL(static_cast<int>(CheckReply::Rejected),static_cast<int>(link.check_frame({"CHECK",nonce,std::string(32,'b'),1},102)));
    TEST_ASSERT_FALSE(link.connected(102));
    link.hello({"HELLO",nonce,"CHECK1",0},100);
    TEST_ASSERT_EQUAL(static_cast<int>(CheckReply::Closed),static_cast<int>(link.check_frame({"CHECKEND",nonce,"",1},101)));
    TEST_ASSERT_FALSE(link.check(std::string(32,'b'),102));TEST_ASSERT_FALSE(link.configure("real|1|.01|1|actual_ids"));
    link.hello({"HELLO",nonce,"1",0},200);TEST_ASSERT_FALSE(link.check_only());
    TEST_ASSERT_TRUE(link.configure("real|1|.01|1|actual_ids"));TEST_ASSERT_TRUE(link.arm(link.proof(),200));
}
int main(){UNITY_BEGIN();RUN_TEST(test_wire_crc_and_corruption);RUN_TEST(test_three_way_proof_and_fresh_lease);RUN_TEST(test_session_sequence_and_replay);RUN_TEST(test_configuration_is_mandatory_and_not_a_default);RUN_TEST(test_device_completion_is_not_host_save);RUN_TEST(test_only_test14_has_a_workflow);RUN_TEST(test_check_session_cannot_configure_arm_run_or_export);RUN_TEST(test_check_challenge_close_expiry_and_replay);return UNITY_END();}
