/**
  ******************************************************************************
  * @file    face_data_params.c
  * @author  AST Embedded Analytics Research Platform
  * @date    2026-12-07T09:43:11-0500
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
  0x81eec089a3882cf0U, 0x1a13ecd643a88186U, 0xcf7f24f67445d74dU, 0x81e0afe19d24be22U,
  0x8981ee1dfab03833U, 0x25e681e6a5bba8bdU, 0x1c5818afea27c7d9U, 0xd8417ff653692d28U,
  0xd8ac811012f9e4c5U, 0x3cb3000128fbU, 0xa23affff6f2aU, 0x8bde000125cfU,
  0xa141ffff0c4cU, 0xa7e1ae7f9dfd7f03U, 0xf4b85cb95fba977fU, 0xe69e5733b215c8acU,
  0xe0a38106c6e6c831U, 0x14fcba179c1c245bU, 0xc3816dc0297f14c8U, 0x7fd716573fe84abfU,
  0xff2eee44811cea38U, 0x5503efe82c5701c8U, 0xfffffdf1ffffeaa9U, 0x1dcdffffe417U,
  0xfffffe2bffffe59eU, 0xfffffe430000451fU, 0xbe23fb1281c3e1e9U, 0xff645157fc7ad89U,
  0x7f58310c3128f302U, 0x26408f814538e2cbU, 0xfc8169afaae4fe62U, 0x7f81643002e5f2f4U,
  0xa64219f9a77fd2a6U, 0x820b2d23b67fd857U, 0x5d7fd10923a816c4U, 0xbbed7f32e392203eU,
  0x81b6692ded6af05dU, 0xc55871ec06a97f30U, 0xaf04217fc61329e2U, 0x5988b560f75a7381U,
  0xd71a5e07d64d7fe8U, 0x7f5b500ea5b5e9ccU, 0x55000008e3U, 0x912ffffed9fU,
  0xfffffd5400000a3bU, 0xfffff77a000001a6U, 0x15bfffffa82U, 0xfffff5c6fffff587U,
  0xfffffbc0fffff8adU, 0xfffffe21fffff488U, 0xd9357f20119c230bU, 0xe94a0f52122e9759U,
  0xa2f433202ccf3322U, 0x1f81ef174f51897fU, 0xd803e252d00f1d7fU, 0x3353d6f4b630bf63U,
  0xd0c766a04c81f251U, 0xad270e7f50572946U, 0x8181283f1ca4e743U, 0xc21ead3d7f7f442bU,
  0xa2f0c57f17ea1d60U, 0xb34681522660370fU, 0xf8c78bbafd9a8146U, 0xa20feef014326ed3U,
  0xd2e032529fc0946bU, 0xd7ebba1f363675c8U, 0xca41699e81212611U, 0x8109c44339267fa1U,
  0x3c4ffffe4c6U, 0x28b0000154eU, 0xfffffb7bfffffefeU, 0x186c00000617U,
  0xa7ffffee0eU, 0xfffff1adffffed2aU, 0xf88fffff0cbU, 0x18d8fffff9a4U,
  0x11e01d8e9903cef4U, 0xf212c81415a93081U, 0x7fe0fc0018882be5U, 0x8119edc1fef7f63cU,
  0x2581bdf003dafd7aU, 0xd517012b53a9d742U, 0xfd0d247cfb359e1dU, 0xe30a81103a012fdfU,
  0x17add7888ec165a6U, 0xe8662e1be07fb3a8U, 0x100b1529fdeeeb0U, 0x6009c1535381a5ecU,
  0xb1eb0bd822f43c92U, 0xe10ee3b5f14e0c81U, 0x7f0f312deee94901U, 0x84f387de010700a9U,
  0x90f3602f06cad9b6U, 0x2bbf0681df2b10e7U, 0xa5d65bd4a24ac0deU, 0x8125160f70e73613U,
  0x81f2fc06e14a9a2bU, 0x4d0c13eff2329f30U, 0x2c144700910e1710U, 0x3c288129e6fab56cU,
  0xd33200deb868e03cU, 0x282f1a630b7fe019U, 0x71bade42cc295e12U, 0xeaef8f1ace7c4c7fU,
  0x4242e00e2019d21cU, 0x7cd257c381da46fdU, 0x5b36160fc2c3043cU, 0x20cb3ed8b881e94cU,
  0x7fb51cb429d90bf8U, 0xb84bebc832ab0b22U, 0x7fccc3d530d94d0eU, 0xbe1b190524efca58U,
  0xe1372de523cff110U, 0xde281cf0c07471fU, 0x6ebbc212e4f2a82dU, 0xaa207f0b21381ec9U,
  0x2d4dc9d71f4bee52U, 0x8188ed2cd6201cfeU, 0x4ebe81d22167b643U, 0xc8fae4aa0a4fd130U,
  0xa7a45756170236adU, 0xe2f50c8117a6c8efU, 0x7fead43e26e7210aU, 0xf1e946c919a4cb36U,
  0x48be5c4b3ba0c40dU, 0x16c21333f8f17f61U, 0xe5ff09defa81edfcU, 0x11e8190ff0ee3cccU,
  0x22410908161cf5eU, 0x49dc9940d437b0d4U, 0x2e2d62a8131b40eU, 0x30232b0c67b81ffU,
  0x392581c538fdf500U, 0x2df6ebf9b9b9c13eU, 0x2027e9370ed3d39aU, 0x8103165c72a4f602U,
  0xc8d011312714ddc8U, 0xc6cf9b81fc03ed02U, 0xb2adfbe504102033U, 0xa85f151ffe747ff2U,
  0x69800001263U, 0xfffffa220000014fU, 0xcd400000f43U, 0x46b000015aaU,
  0x7a8000011aeU, 0xfffffb5c00000417U, 0xffffe707ffffed42U, 0x414ffffea96U,
  0xfffff38a000002a7U, 0xfffffefb00000617U, 0x306fffffe63U, 0x1ff00001354U,
  0xa15ffffe671U, 0x6a600000400U, 0x211000003d6U, 0xfffffceb00001b12U,
  0x5be6e0c7f137d5d7U, 0xe0354d36f56108c5U, 0x2489c6627fbb812fU, 0x1436fe0a752a7881U,
  0x357fcf27154cad81U, 0xb3291ff6c844612cU, 0xb2fbee3864d7ac2aU, 0x38f9f54668d97dafU,
  0x393af6267a7fb34aU, 0xef88102e7b7f46c1U, 0xb7b68b56a0f71f1aU, 0xe7c01febecaeee04U,
  0x2ed50a11e639b04dU, 0xef457f1d811f34f7U, 0x7fd1afea274829ebU, 0x9afd3a467d117f11U,
  0x504819c709a8d125U, 0xdc341f6bea1b7f7fU, 0xf835c34741361093U, 0xa4987f7f40c81e4dU,
  0xfe1c214258c9d91fU, 0xbf32f67f87fa1fe4U, 0x893e477f0b0f283aU, 0x818171152f1a1149U,
  0x377da92c8151ab57U, 0xa5812eeb031dcac8U, 0x273759bb5e7f15b7U, 0xdb30b14f0fc42daU,
  0x7f27d614ebf9da0cU, 0x81d128981a330c3bU, 0x248152f92b767a81U, 0xf7a80612eef5c6e2U,
  0x2afa817ff94281bdU, 0xee506d399fb0193U, 0xe8ac7ffc375a3c15U, 0xb8a20d42817f2920U,
  0x1d53fffffc2bU, 0xfffffe92ffffebffU, 0x7e3fffff777U, 0xffffe13fffffed81U,
  0xffffed54ffffff46U, 0x83fffffecc2U, 0xffffee4ffffff562U, 0x1354ffffff98U,
  0xfffffdfc00000160U, 0xffffe529fffff2d6U, 0x2adfffff5c2U, 0xfffffc3d00000590U,
  0xffffea2400000900U, 0xfffff284fffffeecU, 0xfffff005fffff43fU, 0xc26000019afU,
  0x46c57298ded4f8d7U, 0xeee7231bc94b0e59U, 0xc22dae48b13f0d1cU, 0x7fbfb69463b7fc21U,
  0x3de27cc4b3f6e4e6U, 0xe0b419e3dc4db07fU, 0xef27de0c016bdde4U, 0x50da0ac458b9d3d4U,
  0xf524eacc1d6c8143U, 0xfb42e2f3edf318f9U, 0x62c94ce3d3ec4138U, 0xfc64165e2c5e62ccU,
  0xf01dc7cdf05c905aU, 0x3747e1dd41fe36c6U, 0x7fc33be29ce9572fU, 0x626256320534ed9U,
  0xf144ecc91d3b8133U, 0xd02febcc0eeb2dd0U, 0x54d420f9e8d927faU, 0xc8400434262648cfU,
  0x63f2e109c41625feU, 0xb4de5849366dc638U, 0x8137093d5058c8bfU, 0x3aa3fcfb31d5ea25U,
  0xfd43dcd7211c935eU, 0xcd41efcd41f13100U, 0x77dc4413b3df4118U, 0xd057477f350f5fd3U,
  0x47d039c6def5fcf6U, 0x1aadfa19f667fb3aU, 0xc404cd321c4afbeeU, 0x7fc7e3e10dbced0aU,
  0x39dc61d8b50fcaf4U, 0xaaa212c8e67fc572U, 0xebc2d5f2487fbfadU, 0x78c511f157ecf10dU,
  0xf231e6be1a4a8139U, 0x163aeedd0afffee0U, 0x64c521fb05e0330cU, 0xc8240f74222653e8U,
  0x5cb00cd1f60411e8U, 0xf2900e2c0e7fd933U, 0xc9e2f1202845d7d9U, 0x6dbdf9040fbcf9eeU,
  0x4bee38e003f303c9U, 0xf7f74b48e700e71eU, 0x8123fe45b724d1f1U, 0x24e1d6be70e5f32eU,
  0x22b03c33357911bU, 0xe11ed2d437184cdbU, 0x70da47e4def26b1cU, 0xc95b6a7f181c43b9U,
  0x269e2b06b2ef3201U, 0xb5c157050c5eec4dU, 0xaeeaec4f1144f591U, 0x2281e8ea36b3d80eU,
  0xdd3fddc2fa2b813dU, 0x1120def545d42ac2U, 0x60e34201a2e44336U, 0xd4112150363532c0U,
  0x5f9e1efaaef4fb03U, 0xf68d2439fc53cb31U, 0xba46e3431b20c681U, 0x50d009ec36b7e518U,
  0x22c24c23bee0fc06U, 0x3da263bfa13bb2aU, 0xae25c75c0c32eed3U, 0x40bde9ad3a81d541U,
  0xdd46d8e927318122U, 0xf53ef1d828e925daU, 0x40ca1e01f3d85916U, 0xb62b0f47250528ecU,
  0x3ae608e4b4fa4becU, 0x5b8470bf82cb907U, 0xdadba867e87f0717U, 0xbe5c4be6ae0d132U,
  0xf310dedf2c6a812eU, 0xe043ddc401061ad3U, 0x5ce440ebe9d83313U, 0xe7653e35301262d4U,
  0xe6281dd8ce649f70U, 0xd148c5c823ed58b1U, 0x5ccc5ac1c0ce522bU, 0xf04a42072f3d7ffaU,
  0xe72606cb1d2a812cU, 0xee42e7ce210653ceU, 0x60d63301c7de43b3U, 0xaa31fe4d1a1e47c3U,
  0xe524f0effb2d814bU, 0x124bf5eeffe812d0U, 0x43cc19f1ead62cfeU, 0xf91d292d1d373ceaU,
  0xf9d079a4c9f8171bU, 0xf3e8570ada47be3bU, 0xdc1caa520d25bca8U, 0x2681ed995f94d020U,
  0xc462d2af323b8117U, 0xcd4cd1c91adeffaeU, 0x5dbc51dff8dd7addU, 0xc1544b16223457c7U,
  0xf136f4b01e51a32fU, 0xdc2cd9f8fde51adaU, 0x7fdb5ff5d8eb643eU, 0xf43a1f723b1d6ad9U,
  0xf238f4d0274e8c38U, 0xaa7fc6cdebfe5ad7U, 0x61d043f1e0e269ddU, 0xb0761b3a451558b5U,
  0x11a4393f18de7bfeU, 0xa2df394f0c7ff0f5U, 0xa36cdc5e1104ea29U, 0x8b1c1e032c8f8d0U,
  0x2eeecaf1a2f71815U, 0xf7f8695adc4bbaeaU, 0xaa6fdd7f5060bec3U, 0xca6bdcc36c9bf39U,
  0x4687628b8c09e8b6U, 0xbdc95d49d562f336U, 0xd4d8a2308250d30cU, 0x360fba8177b4d37fU,
  0x36a17fb6b4e91cf5U, 0xba17607ff4ed639U, 0xd2e9bf489934ebd0U, 0x56a8e9af679dd36aU,
  0xe33be9c538348133U, 0xc422e5d714ff0ce8U, 0x3cec16f7fce04309U, 0xea2e1c33103450baU,
  0xf04ad8b811498140U, 0x1840df010fdc24daU, 0x7edb57e7c4e45416U, 0xc8303a7c2f2b2bd2U,
  0x31efcc928328143U, 0x2736eff70b033beaU, 0x77e33dfbc3f05dedU, 0xde54127d29314bd4U,
  0x6814822c5ee0bcaU, 0xe0d5f03d0b68d552U, 0xe470a33bef78eb28U, 0xd7eec7ae3fc5ccbbU,
  0xea32ada82c5e8450U, 0xdd50efeb3ffa23dcU, 0x7ba63ff698ef7b39U, 0xfe7e3b7f1f3570c1U,
  0x7fe60f080bf252cbU, 0xbdb74b540a15ebf2U, 0x93f1e243faf7ece9U, 0x30f0dffb65f81131U,
  0x4c8109b4fd2018e8U, 0x899f83cc25c135dU, 0xc8c1f0fd0307ddbeU, 0x46d4fafa45ecd72bU,
  0xeb20ccd51430812cU, 0x3933f1f1130006e4U, 0x50c83bfab0ec2830U, 0xfc2c3556162949deU,
  0xf320e8d2313d8140U, 0x632f4def4010aedU, 0x68eb31f40ae73c2bU, 0xea431075292d5fdaU,
  0xe629c5c5382a813bU, 0x1837f3f610f313f1U, 0x52df3dfcc2ed3d0bU, 0x73b305a113041c7U,
  0x18a324dca3cedbd9U, 0x33f75c54da2aaa6aU, 0xc801b0481d7307e2U, 0x28a2bf841781df3fU,
  0x4fe147f70cee1de8U, 0xbd23842f035fd0dU, 0x9a360c520319d205U, 0x44b3b9e27fd20926U,
  0x7496f830ad097ee5U, 0x81c42663f124a1f0U, 0x8753c75b2429c285U, 0xf39705e966c8d152U,
  0x4df43cb2f5c446e5U, 0xede56533ee5af326U, 0x81ef0974ca441905U, 0x6b83e2cd4aac0006U,
  0x16f32be610f7fff9U, 0xdbf0334b1063e429U, 0x81fcc7360d1be7e5U, 0x3dd2e5bb00ceedeaU,
  0x49b269c6b5f51a05U, 0xe2f23eeae27fe84eU, 0xbb29cb2d1733fae0U, 0x38b10ba811b6cd1cU,
  0x5abe4326cad00ff0U, 0xcfa25e282b70a55eU, 0x82eaf27f254df0b5U, 0x739df9dc30abfc02U,
  0x6bf7e9af9af97305U, 0x81df7f500552cfecU, 0x9304c569fc15e998U, 0x995fedd1ed9d449U,
  0xe542cfbb352d811fU, 0xd22bdee405ec1bedU, 0x41e12503dfe7351fU, 0xf12e3d47202955aeU,
  0xf929eccf0947b43dU, 0xf823dfe432eb38ceU, 0x7fe061efb5ec4ef8U, 0xdf5c2456361546e3U,
  0x4cc0da2c12e93cccU, 0xbdd03a54fc36dd04U, 0x8101f26c102fe9caU, 0x3beac2d951e1e9f3U,
  0xf533f3b91f44863eU, 0x2338dcf8311028e6U, 0x7ff243f8b7e75cc0U, 0xc04f447c101e42cbU,
  0x54991318b6fff3e0U, 0xa5c02e38e263d00eU, 0xb9f6c6371125c981U, 0x16f2fed61ed5db47U,
  0x67acdd43c10d3908U, 0xdf96715b287fd5fcU, 0x99e8f06a5559d197U, 0x75a8baff29b4e438U,
  0xf443d6b81d578132U, 0x2145e8cb15ef2bc6U, 0x7ad641f7d5e43ce6U, 0xcb4b2057332f3dc6U,
  0xe044f2e31b608146U, 0xdc55ebc724fd43ddU, 0x7ac60803a9ca6cddU, 0xd1372a7f263473cbU,
  0x369b1139b7fceae8U, 0xb7bc53ffe37fa53fU, 0xc6d8cf3b233ad8a3U, 0x2c020ac8fdc3c844U,
  0x2881b24ecdf05ceeU, 0xaaad744a2a7ee7ecU, 0xd6331f661151c3ceU, 0x4cdcb3f354bfd3f7U,
  0xf621d4ce184a813cU, 0x1030edef240e2cf4U, 0x70d23ef3aff9412fU, 0xff3535771c2b5ad7U,
  0x4fe56720c3e418cbU, 0x88ea4840f91ac314U, 0x812ab434ba37e1dfU, 0xd11e109b54d1bb39U,
  0xf0a7cf8bcf2e51bU, 0x25167cbed308d250U, 0x2039022d1b7ff626U, 0x688ec0b065bf1752U,
  0x63811907af0411d0U, 0xc8a82b66b47a8ffbU, 0xa6b5a0282e5fdcb1U, 0xd6c016cd45e8cb66U,
  0x4d91ff4de40741f0U, 0xcbb4131ffb7fe54cU, 0xab3301541f43e9b6U, 0xf6d8cd000dbce201U,
  0xa0700000545U, 0xffffef38ffffedaeU, 0xfffff866fffffe31U, 0x2dcffffeccfU,
  0xfffff6d30000066bU, 0x326000003b8U, 0x9c4ffffeed1U, 0x7e1fffffbc5U,
  0xfffffc6f00000a26U, 0xfffff693000002c8U, 0xfffffd00fffff245U, 0xeb3fffffb76U,
  0xffffeef700000118U, 0xfffffb30fffff492U, 0xf7000000197U, 0xfffffd7a000009acU,
  0xffffed42fffff3edU, 0xffffeb8200000d19U, 0x3c2fffffa27U, 0xfffff027fffff72fU,
  0xfcdfffff558U, 0x913fffff94dU, 0x6c4fffffc1cU, 0x272000006c8U,
  0xfffffcbe00000545U, 0x1c2fffff022U, 0xcbbfffff030U, 0xfffff723fffffb65U,
  0xd98fffff22dU, 0xffffeed8fffffc21U, 0xfffff15f00000cd2U, 0xb6000010ffU,
  0xb352855b47508291U, 0xb44dac52989e4c82U, 0xa92b3c4a31a253b8U, 0x50938796985b2e33U,
  0x3a3fde9c54b43a30U, 0xabafae8d9ea58d47U, 0x3baa8b59ba493281U, 0x9a94e69c418daf46U,
  0xfffff9a1U,
};


ai_handle g_face_weights_table[1 + 2] = {
  AI_HANDLE_PTR(AI_MAGIC_MARKER),
  AI_HANDLE_PTR(s_face_weights_array_u64),
  AI_HANDLE_PTR(AI_MAGIC_MARKER),
};

