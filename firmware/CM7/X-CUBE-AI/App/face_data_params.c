/**
  ******************************************************************************
  * @file    face_data_params.c
  * @author  AST Embedded Analytics Research Platform
  * @date    2026-12-07T18:19:22-0500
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
  0x810bc198c6b54720U, 0xf1cce2d5f1b48191U, 0x9c4e2bef647faa26U, 0xbce7c3fd8145c273U,
  0xc381f63e11b92f56U, 0x46258115d9bed3ffU, 0xf5feeb1d207a1c1U, 0xad1a30fa44607ffeU,
  0xe9adbedbf8ee8194U, 0xde5f0000c514U, 0x6be7ffff625dU, 0xb09c000085ccU,
  0x10034ffff1587U, 0x8acba57f81077f0fU, 0xd7a669c61acaa26cU, 0xc3b063309738b181U,
  0xe89181f798ea0051U, 0x2ef5cb20c5542a77U, 0xbb8179b9157ffac1U, 0x7f2ae12e0be058d4U,
  0x1667e646b535d368U, 0x7a4efff71766fbe2U, 0x40ffffd2caU, 0x3e50ffffd002U,
  0xfffffbd3ffffe5ecU, 0xfffffe1800003a34U, 0x8b6e160281cdf0fcU, 0x31e0252e5ff68184U,
  0x7f6458e9541fb702U, 0x2c64ab813f56c6b6U, 0x178a6bb3abafed7fU, 0x6b8158221eda030aU,
  0xdc0942daf57fd197U, 0x81f51624e450e33cU, 0x6e5f860051810f8dU, 0xd9c37233c0815909U,
  0x8ab816041a7f133eU, 0x95be7fd910f46211U, 0x81032848c32435e0U, 0x439686481f177f89U,
  0xaffd383bb54b7f31U, 0x687f6a0e8faed0bdU, 0x9e300000979U, 0xfb0ffffea73U,
  0xfffffe03000011ccU, 0xfffffabd000003edU, 0xa9500000989U, 0xfffffd11fffff7e1U,
  0x6f400000489U, 0x95affffee1eU, 0x812e7a213d012e2eU, 0xd8bd0d7316dfd96aU,
  0x981248f62ee7441dU, 0xd9d2cc5d333fed7fU, 0x8ffaf731f9db137fU, 0xc47f8123ac05fc59U,
  0xa577cb26812c59U, 0xf1c00a4724ec3052U, 0xbf81394043abbc1aU, 0xb37b37f497f5032U,
  0xdea1f47f32081457U, 0x213fd83d6376300dU, 0x39ead5c6d7cb8121U, 0xc3b9f4fc4d4b3a87U,
  0xe5060f4681e3b434U, 0x8109ce205b257f92U, 0xbf97fabb4ef70e6U, 0xc70317637fc157abU,
  0xfffffefaffffe458U, 0xfffffc320000119eU, 0xfffff31efffffa28U, 0x12a500000e29U,
  0xfffff053fffff4dbU, 0xfffff2b2fffff4d8U, 0x16cdffffdd20U, 0x15fffffffeefU,
  0xf5ec2582962fdcdeU, 0x904b5fd01ec3081U, 0x32f1d8e81881b704U, 0xb01ee8b9aaf6cfe0U,
  0x19eabcda2cab0f5aU, 0xba28f9087fca0222U, 0x1c82f441cfb9201U, 0xcee98113280f3adfU,
  0x1981dcd9d4d519a6U, 0xfb745f1e2e3bbacbU, 0x23cf58a5dfbec6U, 0x3f43b07f439bdb06U,
  0x94f649c3c9d33781U, 0xbd22b2cd064208a7U, 0x40f71721dc1e61c7U, 0xb2c881971efeee93U,
  0xde257e2524e5c5c9U, 0x7abf281d33e6512U, 0xae1becc08171de09U, 0xd12ee14b6d14140eU,
  0x9bec30fbe909971bU, 0x352d1be1810da9e7U, 0x7f2dd4dd851ee740U, 0x4be5b8f7dfc1995eU,
  0x144ed0b19c38e5f2U, 0x7f522e25e863b70fU, 0xf881e746d01030b7U, 0x24df99f20d422f0eU,
  0x1d289f158147c8e7U, 0x51ec35a1b2d046abU, 0x147feff624cf120fU, 0xcd622d3f1dfb54eU,
  0x63ec400448c808d8U, 0x815d28e844834b3aU, 0x35e6bed8d6b0f366U, 0xbd224d7f1bf4e214U,
  0x214200d28051123U, 0xe7ea81cc0b1b4c1bU, 0x57dcdc391787a62aU, 0xd7ed7f0016f8291dU,
  0x5347ff0719d8025eU, 0xc681db56274d21cbU, 0x7fbfacd55e67de45U, 0x83f207d02338f563U,
  0xcdb94524faee49b9U, 0x3d6f6811be9e8b8U, 0x7f25c4241fd6461cU, 0x9a817fcc2dad9b5bU,
  0x26cc493e3e81c621U, 0x6e8d6f00b4d64c44U, 0xe714099fc6dd19c6U, 0x24fe2af9cffe6281U,
  0x111cf6ba8122d421U, 0x5ecfca1b0024ddd5U, 0x2404fb2faa2a81f6U, 0xd0fe5cb6ab7fa4f7U,
  0xf47885a347281716U, 0xff9024ee81bab346U, 0x2a21cb02d4f4daddU, 0x8f2a267f549a061aU,
  0xe9e753166c3012b1U, 0xb1a18a81f1e3f366U, 0xe1811cbd005f2b0aU, 0xcc4dea47487763feU,
  0x1c6300001647U, 0x60cffffff98U, 0x44c000008eaU, 0x18350000146cU,
  0x10bfffffcd5U, 0x95a00000ea8U, 0x6e1fffffb5aU, 0xfffffca500000dadU,
  0xfffffbfdfffffc84U, 0xfffffbb9fffffdc7U, 0xfffffb1cffffef18U, 0xfffffeba00001288U,
  0x7c3fffff238U, 0xa0e00000835U, 0xffffff84000008deU, 0xfffff20b00000b4eU,
  0xef14a8ddefd00bccU, 0xbd7f5262b37f0cc3U, 0xf4e4117f12fe2f24U, 0xc46bef2a6b123dddU,
  0xee7fc35249c73881U, 0x9b522920fd797fc2U, 0x9e5edc1575ee4032U, 0xd27d46058b13bdaU,
  0xc032e0507f4f814bU, 0xe2f18119587ba781U, 0xfb354ff2d41e2c07U, 0xa331bb9a21a6ee7fU,
  0x13c306cee800b07cU, 0xa9572606ad459526U, 0x2381317af15a159eU, 0x8bd5f65b7ffa7f25U,
  0xd32d812714ea0b6aU, 0xeb5b2e7f814cfb50U, 0x112d4c290efc3098U, 0x91dcf37f6a816235U,
  0x811000577091e139U, 0x8103df5b20241f32U, 0x11502f530004c681U, 0x812e4a0443012e41U,
  0x7735fc81b821d769U, 0xa9b9173effd9b81fU, 0x3b06b217817fc4f1U, 0xf19052e4b1233e90U,
  0x6c5bec0bdc811e3fU, 0xe6051efc56584103U, 0xfa78140065edf14U, 0xa88d4b51874015d6U,
  0x353cea463819fde4U, 0xe926db1165d2faafU, 0x81aeba5d1029810cU, 0xd5817f609779bd24U,
  0x800fffff720U, 0xfffff90c000004b2U, 0xb70fffff8fcU, 0xfffffcfeffffefc4U,
  0xfffffe72000002aeU, 0x44fffffe3c6U, 0xfffffbcaffffec1cU, 0x126affffef82U,
  0xfffffccf00000421U, 0xfffffc2ffffff0baU, 0xfffff9c0fffff2b1U, 0xffffffb6000000b8U,
  0xffffeb17fffffd98U, 0xffffeef4000007a8U, 0xfffff709fffff1d2U, 0x234400000b58U,
  0x24d34d05e1c7c7c8U, 0x6ecec18f12c0a4dU, 0xf345dc1fc21e6332U, 0x59a9dd814abed70dU,
  0x16e737fca2f3cecbU, 0x378123dae318a76bU, 0xf347f5002a3f3b1aU, 0x5cb36997519cbde2U,
  0xb22eddc3155e811U, 0xb7efd7073bb3f2ecU, 0x43b775cbc7eeceeaU, 0xc457ef54cf7f5aabU,
  0xd70eb0b10d4c5568U, 0xdce68fe36beb3bc0U, 0x2ad55db7c1d5e2f2U, 0xdb06cc4f057f42e3U,
  0xdd470ea92802f523U, 0x81dcd2f43bdf2fd1U, 0x4bc32bd2e5dad9cfU, 0xa518d81d162e2cc9U,
  0x60f28137ad24a1e6U, 0xffd54902184ef22eU, 0x9f3fd526653d5846U, 0x48b06ed41caeab2cU,
  0xfe4ae8a525dff340U, 0x81e7f0dc4ae021fdU, 0x61db56e6d4bcc4eaU, 0xaf26083c031c43ceU,
  0x47e3f8dfc50dd1cdU, 0x4684f419e578da2cU, 0xdf12ec2b11407d29U, 0x7f930b911ba7d2e0U,
  0x17e42d039a2ca2e5U, 0xec8108dadc75a24cU, 0x1adee4004d6d4be1U, 0x75b521945eaeeafdU,
  0xe2480ba12f2cd41fU, 0xb9e1c60434d802f1U, 0x76c91ed206e3d1d6U, 0x8113e15307262deeU,
  0x30c2d706d3f1dabaU, 0x1686040ffc7fb026U, 0xf6f7fee4123f0950U, 0x6a9617acfda7e4e7U,
  0x5de6501ad40481c6U, 0x37f35530eceb0b2dU, 0x922cf570f33a473eU, 0x59d32aac4fcdeb18U,
  0xee3a3a814b32101bU, 0x8b869f0069fc55c7U, 0x1ab670afd3c9e6f0U, 0x97451d60ee31238eU,
  0x35cdf340b4d5fcc3U, 0x33ba39d1f939e05aU, 0xa727f84635337af7U, 0x37a9378152ada61eU,
  0xca29ea9632c3ea3dU, 0x96c4b91975aa23c5U, 0x42de5ecdb6c1acfdU, 0x81e0ee391e69249bU,
  0x6394d13981d4deedU, 0x2aa91409cc2ab94aU, 0xd467cd25071e4bf5U, 0x5ac16ea448caa71cU,
  0x1ac86256afbaadbfU, 0xcf5350ff805ba2cU, 0xa02bf055091f452cU, 0x49ab5d8121b1bb29U,
  0xc574f7ad4603b517U, 0x8fe7d6e270cc35efU, 0x28a51ed6eac9d4f0U, 0x8129e017082804efU,
  0x2ce4f423a3b41ce3U, 0x22881be9ed2bb211U, 0xfdf4e137d66f7f42U, 0x27be419069d3a841U,
  0x5fa0cd33f4dd114U, 0x81c7bcea39f303d7U, 0x2be046e2d5d7ddf6U, 0xad2cf3fe05245ed1U,
  0xeb2a53a2d22b2a7fU, 0x8ccfd2ce66aa6ab8U, 0xd69c7091d294d716U, 0xd11de2f9fc556fd4U,
  0xe02543b428d5f31bU, 0x92cbc90a37e344dbU, 0x55d356dee5d2b099U, 0x8111cc29fd2a3aa8U,
  0xd53bfed0e9cfdd6dU, 0xa8eee7fa58a209a6U, 0x69925cc1b5ab9881U, 0xa7ff0d1fec6936d2U,
  0x12e23f07a3bfc5e5U, 0xe3cc1de1de02a147U, 0xee2dcef9291835eeU, 0x34962a813c8aae18U,
  0xce69d3a630dbf105U, 0x81ced70f3fd3fdceU, 0x389b51b0f9dadbadU, 0xa53af80bfa4958c1U,
  0xf50f1aa736111511U, 0x81aeb72a3ce91fd0U, 0x20cb5fcee2d9e3f9U, 0xb407fc26ff3655baU,
  0xfd2414b12b220318U, 0x81ecd20022f349dbU, 0xdd938d6e3ebddd2U, 0xa231f8140b1c2fc6U,
  0x1acb3b76f0d511f4U, 0x7f20c3af478fd08U, 0xcc7f0c4e16fe4d6aU, 0xfee42bac13dccbe3U,
  0x38fad3139e018113U, 0x34f14c16f130ddf3U, 0xc867e5565934345cU, 0x26d231b715b09a12U,
  0x3d9f33eca6e7a0b9U, 0x19b52622e0220a66U, 0xe7f2be07e532224eU, 0x46a9ec815cbad65aU,
  0x28b62e2ac016bde4U, 0x6a240e4eb0ec344U, 0xfcf3cd23bc2d6529U, 0x6081188350a4b847U,
  0xcf3d039b4c34f328U, 0x81cdbaff46071de9U, 0x1cd63cd5f9d3eddfU, 0xc515ea18f83335a6U,
  0xc95ae7814f25f62fU, 0x9db598414ac847ecU, 0x6fd255a5e5cebbd8U, 0x8608f6550d3e08caU,
  0x122851a127f6eb18U, 0xbda0c32341cb50c2U, 0x5cd32fc4e9e1d181U, 0xb338e055094b30a4U,
  0x1cc31032c4d7ecd3U, 0x31ddf010ec63d42fU, 0xe152e110f1447f31U, 0xfdcb32a150e8c8f6U,
  0x10fd4aa321b1039U, 0x81e5f7015dbd06ceU, 0xfa9d3ce7ace8f00cU, 0xcf5bf048dd3147caU,
  0x7fe8e73dea0e0dbfU, 0x39c94d4ffb202bfbU, 0xabdbb95328fc424aU, 0x34e717c968fd0556U,
  0xdc38048150f2f83dU, 0xc2b29d3e3ed858fcU, 0x73b145aedbe0a894U, 0xa541e551fc4801d5U,
  0xe72ac9b217e5d639U, 0xadbbe9ee49c916dcU, 0x25817eb8a5c2c3efU, 0x94431059f23d74c5U,
  0xf2210eb84201da3aU, 0xa1c109fc3cbb07f6U, 0x7fdd68c10adbc4f2U, 0xb137e96cee4662a3U,
  0xeb4ebe814e0add37U, 0x90c9cb2436e309ebU, 0x4dbc52c1c9dfe0b7U, 0xc42dfe49f72936aeU,
  0x26d52e11a7e48cc1U, 0x1fe64131e52ab243U, 0xe705eb343a407b0cU, 0x31a020811ea0cb25U,
  0x61cb5e2df4fc8aefU, 0x53c91b2cd11021f4U, 0xb253ee67281f5a7fU, 0x4ebad6a264cae2e8U,
  0x4795e646810200b7U, 0xf7e7f62adf2d9bf9U, 0xca32d91a120773d8U, 0xe3847d8160bca246U,
  0x370a32e8d1c2f7c6U, 0x1dcd2b23ea4bf338U, 0xaef8186cdc3e7d42U, 0x798729812db2dbefU,
  0x10141018ea1481bbU, 0xbfe293b0a6ff84bU, 0x901bd366540a5c55U, 0x6badfc8dd4a6b7daU,
  0x45d72311a9dfe4e4U, 0x9e2fdd9ef57d035U, 0xe03df709370f4908U, 0x2ca6448116b2b41fU,
  0x33d30e35bbb3c0baU, 0x44a73de70a25b74eU, 0x811f015d3d482c4dU, 0x7fb255881292aa01U,
  0x611abde88bd6e4e1U, 0xd5e74832eb40db07U, 0xc608d249191943fcU, 0x5815faefba68e55U,
  0xdf47c5a43cf7f3f9U, 0x81bcb2272aea2de7U, 0x2cc651d8eae8c0ccU, 0x881bdf3afa365bacU,
  0xff23079023243d49U, 0x81aab5fa64e33dc2U, 0x1bc064bbb9bfe3c0U, 0xc12efd2c074140bbU,
  0x62c5f172e4b7b4d6U, 0xfc043e32f50bff10U, 0x811bf469072b6a2cU, 0x53ba02a542c6d3ddU,
  0xed4846814321e823U, 0xbdbea42d5bd12cefU, 0x6ede2eb1cfcbcc8eU, 0x912d0661f6340eb6U,
  0x5194f34e81ea9eb6U, 0xd7bd0e2bbd7ba426U, 0xafffc1f4ed3337d8U, 0x25b3708e24c6d34fU,
  0x75c6996fb80fc3e5U, 0x4c9d7f1b045ffdd5U, 0x8ae8eb7666647923U, 0x6ca52eb41dc2b145U,
  0xfe4beba02b35fb33U, 0xa4e2be0343d93bccU, 0x4fd15ac2c8cec596U, 0x8110e33cfb4819b2U,
  0xa5c5fc11e56ed26U, 0x81c5e4ba65bf65d5U, 0x4e9b35d3c3a5c692U, 0x892b0059022364baU,
  0x26abfa5e94b5cde6U, 0x10c02beaea5dad46U, 0xb305e623263d38efU, 0x46cd7f9d03bcaf3cU,
  0x389fa35ecbc205f5U, 0xfab8300a1452dbfbU, 0x1a30133f2c3b3e2fU, 0x6bbc0c81589daae5U,
  0xcb4ca3814f1e0f48U, 0x8bac8c3d69df6003U, 0x63a25ea9ccd3b1f5U, 0xa937ff6dec484fd3U,
  0x3ed74649a4c5e5e6U, 0xd7fe1f0cdf06dd28U, 0x8132d73000265a03U, 0xf9d7649b35cab333U,
  0x253b7f5ea8a2e6d7U, 0x2bf57000130af552U, 0x4e390e122d3c6d52U, 0x599ac38453a8ec2dU,
  0x2ca6f218810defd8U, 0x38b0ee1aca4ea90cU, 0xdcded7030b3b5904U, 0xfdc06aad35e5c950U,
  0x34af1858d8ea16f3U, 0x10ceecf8eb7fef4cU, 0xcb2e0135db386fecU, 0xbd3109619d0af26U,
  0xf8700000ce7U, 0xfffffae8fffffccaU, 0xfffffdb200001349U, 0xf7d0000075eU,
  0xcf100001042U, 0xfffff86b000016b7U, 0xae900000ca7U, 0xd2900001a99U,
  0x15ca00000eedU, 0x109a00000945U, 0x190000000daaU, 0x24290000195cU,
  0x10aa0000173eU, 0xfffff43800000dd9U, 0x17d000000109U, 0xec00000161eU,
  0xaf4000012cdU, 0x440000005a6U, 0xd1effffed60U, 0x1c000010b4U,
  0x122200000e2cU, 0x217afffffc0fU, 0xacc000003cfU, 0xc0d000012cfU,
  0x19bd000017bdU, 0x28a00000ae9U, 0x213700000c8eU, 0x13f5fffff678U,
  0xed200000ef6U, 0x8a60000053dU, 0xffffec8f00000d51U, 0x39000001400U,
  0xba528661454f8191U, 0xb750bb59a2a44a83U, 0xac284a4f2ba052c2U, 0x519890a49d5a2e35U,
  0x3a3c2daf4fbb373bU, 0xb2b2b4909fa88b4eU, 0x39b5915fc44d3690U, 0x9f94e9aa4690b340U,
  0xfffffae7U,
};


ai_handle g_face_weights_table[1 + 2] = {
  AI_HANDLE_PTR(AI_MAGIC_MARKER),
  AI_HANDLE_PTR(s_face_weights_array_u64),
  AI_HANDLE_PTR(AI_MAGIC_MARKER),
};

