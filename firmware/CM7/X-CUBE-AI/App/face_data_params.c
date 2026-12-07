/**
  ******************************************************************************
  * @file    face_data_params.c
  * @author  AST Embedded Analytics Research Platform
  * @date    2026-12-07T08:31:27-0500
  * @brief   AI Tool Automatic Code Generator for Embedded NN computing
  ******************************************************************************
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  ******************************************************************************
  */

#include "face_data_params.h"


/**  Activations Section  ****************************************************/
ai_handle g_face_activations_table[1 + 2] = {
  AI_HANDLE_PTR(AI_MAGIC_MARKER),
  AI_HANDLE_PTR(NULL),
  AI_HANDLE_PTR(AI_MAGIC_MARKER),
};




/**  Weights Section  ********************************************************/
AI_ALIGNED(32)
const ai_u64 s_face_weights_array_u64[505] = {
  0x8120d282b5ff7c34U, 0xf3dfb9c81a8681cdU, 0xaa4320e44a7f9e1dU, 0xafe4bfff8132ba47U,
  0x9981e5fe28ca4166U, 0xb71bbbfff5aad12aU, 0x317f0e0f6e81973aU, 0xd21615d469123a4eU,
  0xef8d81050eefb2c1U, 0x104d0000057f0U, 0x507effff8a7bU, 0x4ada0000bf4bU,
  0xd3a7ffff1ec8U, 0xa8c9ce7f81125f34U, 0xf9a355c129ae817fU, 0xde926f64bc26c4bbU,
  0xda91d1d5a2eed667U, 0x260ad8fb857f1a5bU, 0xb2817fd00e751dfaU, 0x7f18173328e745dbU,
  0xb72e92ea14ce14dU, 0x6839f01af97a2c00U, 0xffffffeeffffe6e4U, 0x2ba3ffffd46dU,
  0xfffff302ffffea7eU, 0xfffffdd000002b07U, 0xb44e2e088184cd07U, 0x2d3234674d88195U,
  0x7f5c33cc6ff7c3d8U, 0x757f96962d3613caU, 0x2ca8658d9f810570U, 0x7f8a6e5e4c921335U,
  0x8f4d0cb8c770d681U, 0x810cf148dd63ac32U, 0x7f7cc71049970894U, 0xdef37f67be9d6623U,
  0x81ba010d2d7a0540U, 0xb31179fcf9a57f25U, 0x810b3367c24723a6U, 0x6aadf05212475d81U,
  0x81477600a37c74f5U, 0x397f4009aad61daeU, 0x35200000928U, 0x173fffff458U,
  0xfffff71700000e56U, 0xfffffaa400000a1eU, 0xfffff889fffffc97U, 0xfffff9c7fffffc6cU,
  0xfffffd6ffffff676U, 0xfffffd08ffffeff5U, 0x817f5ff94d2b7607U, 0xe102f45bcfecc37fU,
  0xbc0a7fbe4e117ce5U, 0xf815d9667fecd94eU, 0xbf4d443e0294327fU, 0x857fb615ea06c034U,
  0xedb44f24fc07f3cU, 0xd0500d7f15b91e38U, 0xa7c83e174fe12fb4U, 0xe4ba07846451dd1U,
  0xdba9ee7f3c25613aU, 0xb74c812c30730890U, 0xe7029909c081a324U, 0xad4cf31a485b551dU,
  0xa37f242981b8abebU, 0x9212b6366a7f7f1eU, 0xba403b01b40723eeU, 0x81fe16fa4f223e89U,
  0xffffed58fffff9caU, 0xfffff9ca000009faU, 0xffffeeb3fffffa19U, 0x1685fffff234U,
  0xfffffce1fffff9f2U, 0xffffeee1fffff7aaU, 0x141ffffff67fU, 0x2029fffff142U,
  0x5a44c9292fdd006U, 0xf239d011eec36181U, 0x6da3a88aeaadbad3U, 0x81022fa7a7b6e6e3U,
  0xead181ce2abcf32dU, 0xea31ee0532dabc07U, 0x27e43c3b5c1f8137U, 0xe9229038f74478fbU,
  0xb81b488e9bf5dbbU, 0xef3d33f1c25d89b6U, 0x323c54981ebd6eaU, 0x3725cf732c9fc90eU,
  0x92d70dabc7c6f898U, 0xb4ceed81f32e16a6U, 0x72e14502e3497fb4U, 0xabf492e025ed09a5U,
  0xa5195a00f0d8819fU, 0xcd95ff8ac66e62eaU, 0xfccd72d1811c9cc1U, 0xe35b3df46d3be506U,
  0xe8b33f00ec32ece5U, 0x5b6081a1d04a8f17U, 0x4c3b29f09d31fd02U, 0x6c2b8112dbf4ad4cU,
  0x1133109ab55217ebU, 0x5142a7fa0c7fae13U, 0x39bfd312ac0929d3U, 0x18f181f4df5b294bU,
  0x2021a633e034d0edU, 0x7f1b328bad8f4df3U, 0xe56e160199d9dc58U, 0x2481438ca6e2c34cU,
  0x6ab30a9762f727fcU, 0xbb7ffdb035af3d3bU, 0x33aa81b514200b13U, 0x9903323c17d8cad5U,
  0xb46e4eeb2a344b4fU, 0x148f81ef14dd4925U, 0x689ca85c15819b2eU, 0xc028511152013911U,
  0x6174e2d921dbe842U, 0xa981b2591af04eeaU, 0x20c99af33b46e236U, 0x81bbe1a91e38c126U,
  0xa2815b5119226da0U, 0x2bd02d981886bbbdU, 0x7ffbb620f5f55406U, 0xfac842f341a1bf2bU,
  0x6ff542547f8efdeeU, 0x8b5331acae2523dU, 0xcbfae08ae5aabd8dU, 0x2de766b49d0f7f9dU,
  0xe54233b086e48322U, 0x7f018c5bfe2dd3ccU, 0x36ece42e963ba6dcU, 0xdceb36e2dc2881bcU,
  0x433c9c320fc3a09U, 0x2be727069e81c80bU, 0x61f3d3fddfc8c5bcU, 0x81152c5f4f86ec33U,
  0x9cee3c154913ca81U, 0x94cec8b51f19083dU, 0xd0d7e1bd384eec2eU, 0xd47f3008bc784008U,
  0x24b800000c7dU, 0xfffff43200001133U, 0x55d00001477U, 0x4a500002145U,
  0xfffffd6800001123U, 0xfffffe0b000005d5U, 0x432fffffc1cU, 0xd0e000002dbU,
  0xd40fffff9c8U, 0xfffffc6efffffbefU, 0xebafffffff1U, 0xfffffc5700000c56U,
  0xe5bffffec05U, 0x113e00000727U, 0xb1e00000673U, 0xfffff7c500000d33U,
  0x4273b74c28efa5ffU, 0xab22712f1d607881U, 0x1fc3583f2f7ada12U, 0xa1c71ef1c4216481U,
  0x5fd027814a4ff8U, 0xf02d3534b2357ff1U, 0x81a13d4c1ef211efU, 0x2ea1c4ed41371acU,
  0xe146e65912138b0dU, 0xbacbd4273842f0adU, 0x3bb9682c81700df4U, 0x8cd504dece817f18U,
  0xfe310236683e8933U, 0xc53934de817f0db7U, 0x223c787f2066ff25U, 0xe4817f5375ee793aU,
  0xfc65819e1b7ffc24U, 0x224b3259e60a3cdaU, 0xc207f4caabdcd81U, 0x81ec477f7fd03a30U,
  0x813f087f7e160b2bU, 0xa91f7f7fa1fa0203U, 0xcf5f687efe818113U, 0xb2d63bf645107543U,
  0x3d7fcb1fe16981e3U, 0x81812201df1f271eU, 0x38fd9527eb131716U, 0xe10f0bd32f2257d7U,
  0x4f5605d7e6fa122cU, 0xb3c61102ef042d1fU, 0x3681d524cd44e5e5U, 0x210b3108461401ceU,
  0xc7430b1fca42bc81U, 0xc0d0f5f93584bd10U, 0xada8b1f10e1ea31aU, 0xe5ea301f1c56410dU,
  0x1067ffffff7aU, 0xfffff9c0ffffebacU, 0xa95fffff1efU, 0xfffffcb4ffffd922U,
  0xffffed0500000ed5U, 0xa5dffffed3bU, 0xffffe81bffffec7aU, 0x1684fffffdefU,
  0x6f1ffffffe0U, 0x4e1ffffefcaU, 0xffffe3f0ffffe622U, 0xffffff1000000313U,
  0xffffe21e00000318U, 0xfffff0090000013aU, 0xffffecebfffff410U, 0x140900001309U,
  0x2eb3f1530dddda1U, 0x98f3ef37e744f169U, 0x55c812f9ff61d44U, 0x6934d58d7ec8c32dU,
  0xe90b3d1ee32d17ceU, 0xe0a53011dd28927fU, 0xe86493c60c5a091cU, 0x406a389f7e89c6a2U,
  0x54d1e10ec1dd315U, 0xfd0dd5e309bd12cdU, 0x37db7fa0b910f91dU, 0x7dcc31abd6e5da4U,
  0xe051e0df9a160056U, 0x24e1bff1490322e6U, 0x31d062a5b7f10a02U, 0x581cc29f4533df6U,
  0xc75f2db304f7ab4eU, 0xa08e9a51ac25d9dU, 0x43bd659df8cecec2U, 0x94cbaf15d6297fcfU,
  0x554e88492173c6ebU, 0x90d44a485b72f40dU, 0x8162a3e942321829U, 0x23f2681657d08f2fU,
  0xf56d05c9d3c2e356U, 0xf710f6c15501350dU, 0x3efc7f05b79ced08U, 0xcdaed533f6f57eceU,
  0x1716a1ea6340cec8U, 0xc88fee302961ae37U, 0xb97381d7e917250eU, 0x7358f294418ba0fdU,
  0xf1f1fe2b0466cbfcU, 0xc28705fbea5eac7fU, 0x19daa7f9515403e1U, 0x634030c05cf5faebU,
  0xd35e28aff118ad62U, 0x330cccd105e6fce1U, 0x73c24cb933dbdcd6U, 0x8c95ca43e6237f15U,
  0x41c690f77e2716d9U, 0xaa81e643107fbd14U, 0xf4bee2061c29d440U, 0x3c2964e7f7dee3daU,
  0x57f23615344ec2cdU, 0xfeef6058fd061044U, 0xb7ffc56fe20fc318U, 0x1c7f439d70050c1fU,
  0x104b51bfe6ffe8f6U, 0xdea6c7c660096492U, 0xead57fa0fadc3101U, 0xe7c4f342c72a55a5U,
  0x8fdd12f54ea07d7U, 0x9b994ef9573bd479U, 0x9618871f110b3f81U, 0xe439369a53aaad29U,
  0xbb4a1adfa9b9d548U, 0x1acccdfa6ccd2dc6U, 0x3def7ad592abf329U, 0xbc81b626fd392ea8U,
  0x24e8c7191cf5fafeU, 0xb8a9fd24fe29d30eU, 0xe87fc818e6e61cbeU, 0x3d5f2fce27d9de1dU,
  0xf6eff03fd5fdecddU, 0xe5e21e4020facb56U, 0xb1e9ad40f7e5ec04U, 0x283d2e8122b4e81aU,
  0xe07f0bf5f0d4a402U, 0x1a1bd3bd49d942bdU, 0xea227e6febd1f01U, 0x9fbab70ae90a0c28U,
  0xe907b8431bd51dd6U, 0xf78a0707ff15a819U, 0xf78137ca3d1519U, 0xf060f58e66fe961fU,
  0x17232f18fe18c526U, 0xeef4aaab1ef91381U, 0x1aec5bc2d4aef20eU, 0xd0c5c1f9de1f7cbdU,
  0xd74853c59d0ffa58U, 0xf2d7dd1fd54fbdU, 0xfee27fb6e7a20723U, 0xfca8cdf9cf2d7d1fU,
  0xc0246cd2bfd4be1cU, 0x36dddadb22d566f9U, 0x31bc7fbdfbe3db85U, 0x868fb224ce1d7db5U,
  0xc2432005a2ccba74U, 0x2924f7e70cba0bb9U, 0x45a360afe6bacdcbU, 0xe081d306cc3c410cU,
  0xc8fc150f0d081dd4U, 0xc9e32c12cb15a323U, 0xe345810e09f0dcd9U, 0x508fca34794b200U,
  0xcb700fc0d5d3bf00U, 0x28fcd0b711cd15bbU, 0x34b07f99211f39afU, 0xa8d5f003c83562e1U,
  0xf70f44ced2f3f814U, 0xfec6c5f40ad43acdU, 0xad873cae8c52307U, 0xf2b1d829d92a7fc2U,
  0x144028d7ef03c935U, 0xd73acbd3e8de74b1U, 0xdec27fc5f2ea1fc1U, 0xaedecf0ef31d5bc1U,
  0xc6d8156334fd63e9U, 0xc711e73fee4edde3U, 0xea7fe653f8cfe45dU, 0xd1e51ae90303d8d4U,
  0xd82baa09df31b41aU, 0xef182b3dc5f3c3b9U, 0xe17fbe695009cd21U, 0xe81c0dec07f1a718U,
  0x18d00fe9021ccab5U, 0xb1b7263ef819122fU, 0xf0c18c01b5ffad3cU, 0xc610c8148f5d058U,
  0x1e10cff3831bb07U, 0xaf814904061de63cU, 0xc29245bee73ffeU, 0x144c1cae4bc4cc3eU,
  0xc55510b2051db652U, 0xf0fcc7cd3d0829deU, 0xbf967c410bf2ae2U, 0xe4aed217da237f9cU,
  0xca7403b4e4fff536U, 0x38f1bf0a15d24621U, 0x2fec77aadbd9e4f2U, 0xaf81dc3bfa323bddU,
  0x211057dfcbe0c628U, 0x4cb3ddf10fc660b4U, 0x4d27fd1e9bf2cc1U, 0xc9d4c134e5366cc7U,
  0xe4faf75234edf5bcU, 0xc6edbe353546ce27U, 0xd67fa1cbb430301bU, 0xdc6a4e8b58f0aae6U,
  0xe62ee3afd201e833U, 0xd00d16eb76d11492U, 0xdba751db81f71f21U, 0xbe3bf23c72364c5U,
  0x7ce8d529645536c1U, 0xc88144631a160521U, 0x9ad5bb390cb3a240U, 0x226a5adc6627104dU,
  0x43f1100269bb01e6U, 0xbb9cef5bcb70fc79U, 0xe1faa0bfc2f1aa9dU, 0x2b5564a77ff4d040U,
  0xc039e8c9c1e3ca34U, 0x59fdf5dc21eb0fedU, 0x46c272b3bd01ea09U, 0xdbb8e51dd9177ff0U,
  0xf03a2ae6fce1a448U, 0x10e503bb01cc04e0U, 0x61f776a724f0d81aU, 0xeab0cf30c7497fafU,
  0xef62cda816e2a25eU, 0x1306daee22f90cdfU, 0x21e07fabae0316c1U, 0x4c2e839e0105aa0U,
  0xdac8def0dff9c0b6U, 0xf1f12531ffeeb14cU, 0xf30ead371f3129eeU, 0x1324f18117a5ed19U,
  0x35e7291d552ecbefU, 0x21ca2040e63609f7U, 0xe54be64f2ff4ed54U, 0x184dfbe57f1d0b22U,
  0x43e39e5be9517fbbU, 0x8116ce542932c8aaU, 0xaa6d9ef9d5d417abU, 0xcbf548b962b3c05dU,
  0xe0f15e444e15eaeU, 0x162a495cf87ff82fU, 0xcc07f67fc6113a3dU, 0x6c0e66c166a4f5f5U,
  0xf22afd0b7159d4e5U, 0xc5e922565c50c85fU, 0x81d1853716c5e74aU, 0x3f421a9500c29cd0U,
  0x2f21ec2dfb2028f7U, 0x9ae8180f174bc159U, 0x9b6281e9f0eb2f03U, 0x143221824599a311U,
  0x240ce0482cc5fdc1U, 0xf0a83e214736b67fU, 0x8ce7b649270bd11aU, 0x3332409e1bedc5f8U,
  0x442aa7d8e9295e02U, 0x880e525a1b37b7f2U, 0x8fff8b60e3ccb6edU, 0xc1e727e0f7dc8148U,
  0xd457e9c7fbd3ccfbU, 0xe5fbb3f313ec4902U, 0x1b026fd00602efd5U, 0xc6abf342d5277f99U,
  0x12241bd9ccff0740U, 0x11c2e2e041e742acU, 0x13d67fc2b5c520efU, 0xf3cac423ef184fcbU,
  0x5808b05b13f4ecd4U, 0x81f20a363222e81eU, 0x9febb940e1ff06ecU, 0x68660f863de9acddU,
  0xe77f5faaeef8cf2eU, 0x39f2b90457df4f07U, 0x3c015cbaa1b3f3b3U, 0xb38ce641d80b4facU,
  0x4fafb742fc1bb0ddU, 0x85a3ed40ce50c621U, 0xb1b38123c9f4b9b5U, 0x184362811b0ed12aU,
  0x3819855d1171e8d5U, 0xe79855464258e3beU, 0x8113b32f3f5029daU, 0x2b1d19e92cea8e58U,
  0xfe7c05ccdcffde4bU, 0x5517dccef9db44cbU, 0x3ac77faac6d8dbadU, 0xa1b4c727de3228afU,
  0xe6505a01bf1fd91cU, 0x250ffec149ea55f8U, 0x1bd939e2cfc515b8U, 0xd781d12add0273e0U,
  0xff5d13709d3f8feU, 0xcec22b092735b85eU, 0xb4cdb8110218e8d2U, 0x9723d810decc42fU,
  0xfeb199590bf266f6U, 0xa70137395751c7d8U, 0x245ff416f31f0211U, 0x4261b8c87fbace08U,
  0xd035d7c4d3fbe036U, 0x20efbf0636f04b00U, 0x36c56babd4e8dd09U, 0x38ec947da107f00U,
  0x482c392ef01103ebU, 0x81fb1d2b1609f535U, 0xa2de97fac6140903U, 0xe469538e3ccf930eU,
  0xd2784af6a2e3db2dU, 0x41fef7b106d23e16U, 0x69dd7fc60b01fde5U, 0xfb83c70ae1236a18U,
  0x2bc9da26c841e5d4U, 0xf590fa58bf48b306U, 0x999981dbf2391309U, 0xb22778a44621ad49U,
  0x18fce865593d5606U, 0xd3ecd1090b7fe90aU, 0xe66be50fdd3844acU, 0x993b28d510e4c12eU,
  0x10c0000097bU, 0x323ffffffaaU, 0xfffff2a800001170U, 0x19f1fffff91dU,
  0x42cfffffa30U, 0xffffe43100000779U, 0x13220000077eU, 0x6a100001349U,
  0x13cf00000d90U, 0x120100001402U, 0x1281000003daU, 0x1eeb0000153bU,
  0x93200000b79U, 0xffffffa20000051eU, 0x170300000792U, 0x42600000f97U,
  0x522000000a3U, 0xd4400000a64U, 0x443ffffec89U, 0x2e800000392U,
  0x168d0000039bU, 0x13c7ffffe321U, 0xa30ffffdd7cU, 0x3a8000011d7U,
  0x3b400001731U, 0xc22000005eeU, 0x24f600000363U, 0xa02ffffff2aU,
  0xd56000001e7U, 0x43afffff86aU, 0xfffff8ce00000ae4U, 0xfffff43a00001bf2U,
  0xc75285573d488191U, 0xbe48bf40adad4283U, 0xab2740511aaa41d3U, 0x46a28da096501f29U,
  0x3237daa440c12920U, 0xbebcb796a9b3903dU, 0x25c09054cc431984U, 0xa4a422af3a94c036U,
  0xfffff37aU,
};


ai_handle g_face_weights_table[1 + 2] = {
  AI_HANDLE_PTR(AI_MAGIC_MARKER),
  AI_HANDLE_PTR(s_face_weights_array_u64),
  AI_HANDLE_PTR(AI_MAGIC_MARKER),
};

