# Original game file hashes

SHA-256 hashes measured directly from local source files on
2026-11-21 (UTC). Sizes are in bytes. These identify the available
development inputs, not independently verified preservation-database checksums
or proof of an unmodified retail dump. Regions, revisions, disc layouts, and
modified files can produce different hashes.

Only names, sizes, and hashes are published here. Supply your own game files;
originals, imported assets, and generated game code remain excluded from Git.

## Disc images

The PSP and PS2 sources are USA images used by the optional content importer.
The checked Xbox source directory contains extracted files, not an Xbox ISO.
No Xbox ISO hash is available from those inputs; an ISO digest cannot be
reconstructed from extracted-file digests or inferred from the XBE digest.

| Source | Bytes | SHA-256 |
| --- | ---: | --- |
| PSP USA ISO | 1536065536 | `6911d87e805cf114ad79754b935fd50cda625b821d4d556e71305fb4461e9858` |
| PS2 USA ISO | 3533438976 | `096f5bf395c18b2a7d0b132ced56a14ad791299a4ff929ec871e81c5db67ac12` |

## Xbox USA extracted files

Retail title ID `0x56550041`, version 2, XDK build 5849. Paths are relative to
the extracted game directory. This inventory contains 127 files totaling
3,125,220,672 bytes. It records the available extracted directory;
it does not establish that disc metadata or every file from a full disc is present.

The analysis copy at `game_files/default.xbe` was separately hashed and matches
the runtime directory's `default.xbe`. Keep both identical when regenerating code.
Runtime loading does not currently enforce the digest.

| Relative path | Bytes | SHA-256 |
| --- | ---: | --- |
| `0/0.rcf` | 98548443 | `93beaf34b61147d89804b561502abef5373f8d3e8f4d9c1a42f9ab7e08a211cb` |
| `1/1.rcf` | 181424742 | `9c3513013893911e5ec8a2f53a5098a4e6d299389f47f83650da4c6897bcab8a` |
| `2/2.rcf` | 127014853 | `f27a7c4f32105636b5a2c3c99b3d8aee5f0d6acb536506ed6c6a798cc52fac1e` |
| `3/3.rcf` | 155585198 | `e6e7b57dae2594b95e3ce8006229dc61d7cc98604a116c4dd8c4a1a5c173eac2` |
| `4/4.rcf` | 178536589 | `43bd0da03cfe6e2557611f82add6c1402cda4b11e8c6d82097e237a4e5e8041e` |
| `5/5.rcf` | 173564765 | `2eccd740676b3a6d1a2553aae251b820ef3371bd95d630b67b27d27a80ffa6c2` |
| `6/6.rcf` | 155205827 | `59d7aaa24b97fb29c7ccd9bce83760e974be116bda0113e543122d749cc49bad` |
| `advent/advent1.rcf` | 15773824 | `8937aebce276d2d30c6ad5d707b3113ec64fa268c73c8568a73a5d7832658646` |
| `advent/advent2.rcf` | 15549728 | `448055b5d143ed38fd027058c389e30ae1debbe01bcf06addabc34d08ca6a3d4` |
| `advent/advent3.rcf` | 16320256 | `f9e5b988cccfefac7de461c7ae8a312d3fd4a641d91d638e1b3c665326c988c5` |
| `advent/adventa.rcf` | 16499808 | `295f68bca883fa1a450218d907c409f0b489a14c39e9b96f5b012b7044e3d7e4` |
| `art/fmv/adventure3_shortcut.bik` | 9422508 | `7cf13eca9d86429453cceeaa047056ef3c2a0c0bdffbd92f78df93c6040ea2bc` |
| `art/fmv/attract_movie.bik` | 35842828 | `6f553cc763ce30c4faf15cc56c24a47f228c7423e27e2f14651b8cd14c37c949` |
| `art/fmv/car_unlock_coco01.bik` | 5116016 | `9cbd1eccc354ecf0e35bb3e263c3b7ac3e2118b4de2e1f25e05feb2201f115c7` |
| `art/fmv/car_unlock_coco02.bik` | 5115044 | `f27d2967f21d1429e81c987565c03273ff8f55777b661e8faae4afc3b37eda33` |
| `art/fmv/car_unlock_coco03.bik` | 5109820 | `23f82aef06b02ec0f8f97eb92ec8446b19daaf84a68070f95618538476e2f004` |
| `art/fmv/car_unlock_cortex02.bik` | 5109808 | `1e59150c223b541ce8f449e038d2d442a025136bf82cc9e52bb0aadb9019ee40` |
| `art/fmv/car_unlock_cortex03.bik` | 5107852 | `550acc3887caaa3381816593de68d3345e6d1f6d08247bd6de61685ed2e30c40` |
| `art/fmv/car_unlock_crash02.bik` | 5116044 | `2587f919a7376bb27fe99ddb2938c46a79d06787739fd1b7c2848c17627aa93d` |
| `art/fmv/car_unlock_crash03.bik` | 5115144 | `44020529f025b42a6c1a0785bf83132f1eaedeb93b2eb15a10370c3c0ab9bcb7` |
| `art/fmv/car_unlock_crunch01.bik` | 5109752 | `58b7a3ab24082ff7ee0e5e0eb7d4f936f4c46f6162306f2efffa61dfb44f640d` |
| `art/fmv/car_unlock_crunch02.bik` | 5107960 | `d64b9f348be36dbb8faa2463042c0b316daabdc741b42f65d892d100254d7318` |
| `art/fmv/car_unlock_crunch03.bik` | 5116088 | `64dbe39e1aae9f376cc19dffa93e717ded9098e5aef7f8dde8bb8896e70d5716` |
| `art/fmv/car_unlock_ngin01.bik` | 5115012 | `81d5c68f5cc16c99715a3ed076c3c25e19faa842f7e989646d39a61d35eb4109` |
| `art/fmv/car_unlock_ngin02.bik` | 5109696 | `0357b9f8c21caa280042fd70c76fab454687ac421f3526120df0d9165ad25181` |
| `art/fmv/car_unlock_ngin03.bik` | 5107800 | `638f50692d31177fac7e733c9180b0e5a8e33d81e80b9ce07aef47f73dcf3715` |
| `art/fmv/car_unlock_nina01.bik` | 5116176 | `6c421e3a830411bb22f1383563ffc177218885b48ff23e6bccf8d7692eccb928` |
| `art/fmv/car_unlock_nina02.bik` | 5115096 | `eff5362b88bb01d2193d50b2865bf7fbb501b2ce69be9db894ebe28b459a0b01` |
| `art/fmv/car_unlock_nina03.bik` | 5109884 | `f20cdda1f42a09fd8078ec7c1c0fea28e773b11b8991a10c4a1e32a46727fcf6` |
| `art/fmv/car_unlock_pasadena01.bik` | 5107736 | `5480acbd86223748f24fe86af5e3400094eac4c2136c25e4c997314a7a3f03dd` |
| `art/fmv/car_unlock_pasadena02.bik` | 5116132 | `49b891e7ddbbb51b9eb6a7a356406504728e1254dcb943140a5c86c864ec337b` |
| `art/fmv/car_unlock_pasadena03.bik` | 5115140 | `3863c16e68de70f3103c09759eb974496a1b4f1d36cb49c9f4e314ab468f6c9a` |
| `art/fmv/car_unlock_vonclutch01.bik` | 5109848 | `05e02e55f4215aefb99bf77b688bf32b144460292bfdd5f31b1e314eda1115fa` |
| `art/fmv/car_unlock_vonclutch02.bik` | 5107768 | `2dda6840f5b1d8163b67467ce361126307adffdbe3c984dd005d0a9596984a91` |
| `art/fmv/car_unlock_vonclutch03.bik` | 5116116 | `eb7dbc25b916d9227f15ec58ea74612843c0f6b0011268016a08e826c32cf2e6` |
| `art/fmv/dino2_shortcut.bik` | 6777444 | `3c72ae8114a91db93edb1b6a5d2d81d63e74ca12fcfcb4aa8a4d940f5601c7aa` |
| `art/fmv/dor_acid_boils.bik` | 2800440 | `b38dfd4e391fed3f323d8bde1af2e34b8cc0691d4842f102b386b023700588a0` |
| `art/fmv/dor_buttonpress_tourist_crushed.bik` | 4623356 | `2cfaa2ef9dbd43ab54766ea683c7cd956beeb9be7ab92089af4754a67ecb1da2` |
| `art/fmv/dor_camels_runover.bik` | 4871740 | `479cf494124f2fe5393f2f5b863a74e545ac04ed17c2417b82af9be628e3e75a` |
| `art/fmv/dor_cannon_recoil.bik` | 6300080 | `6429d9d5666166b0a9e63ae340a8ec1fe7a610517ca7857559e177544cf3d749` |
| `art/fmv/dor_car_crushed.bik` | 4082964 | `ed396a1ebfe963eeafac814021b891baa7c09df7695e92dbcb26df966661e324` |
| `art/fmv/dor_couldron_boils.bik` | 2949436 | `97f34a85b53142e80467e92193a709f417c8a91180045d2774e651dba244d702` |
| `art/fmv/dor_cowfart_choked.bik` | 14570008 | `29967ab0610ed4181ca9791e3387ac5343df0d946c314ea70279beffa1422cb7` |
| `art/fmv/dor_crossbow_launched.bik` | 3899748 | `d3c470e1df40e3effed83d03978ef3493ec3312101e7f6a667aba2b15055934a` |
| `art/fmv/dor_dangerspot_explodestwice.bik` | 3707064 | `2e378478f951e649dbdb97c8765e6a231552c1ff18758e21d9f88e4c7b9e702f` |
| `art/fmv/dor_dangerspot_monkey_explodes.bik` | 2993680 | `b1eebde811ebf31fd3b6db40b872fbc5d25f0a8bb62f66aac023a3fcf7cc172d` |
| `art/fmv/dor_dangerspot_piano_crushed.bik` | 2266708 | `5e59ecbd9e78f41cf1f16f3c9ed4a476754efbc254b6878bcfb1391dc25928b8` |
| `art/fmv/dor_dangerspot_pirateship_shoots.bik` | 9963736 | `1dc93a675b0c10d45b23a85fa54f7aac292dc815466dba57f92cdf15dfed773e` |
| `art/fmv/dor_dangerspot_safe_crushed.bik` | 5445028 | `10a21c1afe30631630f6d5be775a1d9ab6a676f00e272213025a5dd21fa59a59` |
| `art/fmv/dor_dangerspot_shark_eaten.bik` | 5582660 | `ed5c3d3b20d6cf48f263366c0dc89a0f0535a5a85a6fbdecc171c80b55778aa7` |
| `art/fmv/dor_dinosaurpit_eaten.bik` | 5652916 | `f186a1152d30a99ded20ff1d231a07f798a0b1a4c69dcfa908740df86b5f6bfe` |
| `art/fmv/dor_disintegrator_explodes.bik` | 2242312 | `7e5b05ae38e69416e5fa92c2b91e8e1d2a4069f81c229e0d779aeede6d581028` |
| `art/fmv/dor_disintegrator_zapped.bik` | 2426096 | `1efa977df4407fbd057d926e31696488556c5a8426f9128c2635f914351463a7` |
| `art/fmv/dor_fakelava_eaten.bik` | 5946408 | `4961fddd2398a310286d5554b121af8d4a1329d18241efa55b6908473469e3c8` |
| `art/fmv/dor_gears_crush.bik` | 5565112 | `6b06985f517256f72f1b3837214c9d8701d07eae9a51ce700100390e3170f4ce` |
| `art/fmv/dor_icemaker_icecubes.bik` | 6145056 | `f7ecce25d8a40eb1fa39e5123f26baab98440fdc7a05a6d94d2ebe737766b7f8` |
| `art/fmv/dor_planet_crushed.bik` | 4436340 | `2793e803207673503f920218610e30ae9f7b295592e4b095aad67b1044873c05` |
| `art/fmv/dor_rescue_young_yetti_eaten.bik` | 3819608 | `98af4c60984d42a221fa2b33f416c76a4da73e0fb624ba68d43e73e234c0f0d3` |
| `art/fmv/dor_snowblower_mist.bik` | 3207868 | `d917cf8e5516f2e5debba4a3a2a62e74c1908f082785c0ec3815db70672ef826` |
| `art/fmv/dor_spinattack_tree_crush.bik` | 2750696 | `0d9b7f4c6fc2b27ec0f1d53700fbf21f9c8ede28c14f2a5192189656e6fd9d0f` |
| `art/fmv/dor_standing_between_yetti_eaten.bik` | 5578640 | `347145114d6fd02b02cadd651129abc15b60b479cc53cc9665498df8adc49b33` |
| `art/fmv/dor_stew_beaten.bik` | 2799784 | `fe6ae3e1aed391e15f50e190eee65c5274f37ec9480680a03603edccee400ae3` |
| `art/fmv/dor_taunts_yetti_eaten.bik` | 3477112 | `6e2c12bdd5ea4705448b4879cb7f2556748d0767b6c31317622d3cec37d7a2bf` |
| `art/fmv/dor_thaws_yetti_eaten.bik` | 10043352 | `7ce71a35d797290c5b8455a5ca1c3334401776b403fadd21f2cbd13ed70ca336` |
| `art/fmv/dor_toffee_boils.bik` | 4559860 | `e020ff7bcc118f9eca7cfea1e346c0d5dcfc093652e65d26b91059bf63141f56` |
| `art/fmv/dor_vending_machine_crushed.bik` | 5946940 | `ea524b92659cabb2a8240b4a01115202544f20a8abd26d68b65be5ddf5245ab3` |
| `art/fmv/dor_vonclutch_bombs_explodes.bik` | 2480252 | `059101c64a1ece336f4d3bf01ea69f89d7188482dbc4826b9e212839d3b6d253` |
| `art/fmv/dor_waterland_shark.bik` | 5571072 | `d3fb0faf3077bdc333a9dc2a97017cf42dc0f8802135ed22b3666b80b0e84eaf` |
| `art/fmv/dor_window_fall.bik` | 2926368 | `bfe8211108bec07219056914137cd29edc27205b02cf6f93d51cac23498cffd1` |
| `art/fmv/dor_wire_explodes.bik` | 3498736 | `1e1f765ec9d5a33d07e7bb4f8f997fd334d7396cab94ac15028a6a7b9d8667a2` |
| `art/fmv/egypt2_shortcut.bik` | 5306764 | `69c7951955b5f6340f445694d981e1c877db983cd8ae1a77e5e5c3feb2f80a40` |
| `art/fmv/fairy1_shortcut.bik` | 7026004 | `844cd6e27e2e5b66fc2c66030d46059ecd2ccfe2f392f4968bebcb09fefc2d79` |
| `art/fmv/fmv_01.bik` | 55282844 | `a14c7135eb4832e980949f70e73ab733ae3e02e6fed4db50c9701a36461f78c0` |
| `art/fmv/fmv_02.bik` | 44427644 | `74758380b78c0d94089e44e59c2d16f8a0e447edd5910a9fe9004836110f0322` |
| `art/fmv/fmv_03.bik` | 35815144 | `dee07c3af9751f632d1b7d64f23537dfc20941f74c5f5f1b863ea67e6b8a132c` |
| `art/fmv/fmv_04.bik` | 78919084 | `72d7021d56b6193b6e38faa19fa6d78f55145dce203c34fd40a5d585a4cdf945` |
| `art/fmv/fmv_04a.bik` | 10666872 | `b85cb83775fc9c8da7f1aed815ba16db6fdc293063221a3a7dcee512e0e37170` |
| `art/fmv/gag_drone_cleans_cannon.bik` | 3644108 | `5836d99a57ef3fc9a81b6cda29f9f317952eb2368f7151ab7c02947291b60a3c` |
| `art/fmv/gag_drone_cleans_rocket.bik` | 3472356 | `395b88b0cdc044180b1fa88f20f805092e527a1ff941e16e722fed7b0154d720` |
| `art/fmv/gag_drone_cleans_weight.bik` | 3102500 | `495970c5b2292c19303216e1127102a4c29ec7fa97e45b51b7dfa4f8e2699ccf` |
| `art/fmv/gag_drone_dart_board.bik` | 7098888 | `b238b0e287c2eb1749a3e2ab939c20c808030c3a0ef0bfb4e4926913c1b23072` |
| `art/fmv/gag_drone_fairy_on_wires.bik` | 1825280 | `38ae5e9632198fe665d20e391ac49f3137624537b1318871992b28fffb40ab8e` |
| `art/fmv/gag_drones_fuse.bik` | 3516832 | `87066b821c00263cd7e05beb89b7beee5b60e6fe238d8e4bc4a17bd2c9e61694` |
| `art/fmv/gag_love_tester.bik` | 5379876 | `69ec704918a3a618eb555926533e6a6b2d2e557b04eeaf0f6996475ef7b4ac59` |
| `art/fmv/gag_ngin_crushed_by_car.bik` | 3426440 | `0897f0b3d9b4696239cf6246dc1a0d48d12a5172aeed7677c863b191051a665c` |
| `art/fmv/gag_pic_booth.bik` | 8212236 | `8efe59e857856f183a2b5e9156c7b771d22b865da5ca386b8be2502120cb3150` |
| `art/fmv/gag_poison_candy_apple.bik` | 10392164 | `d65e430fd1cead83ab1ff0f25ee24815494b8e3d11e936acb293c5f39c60ef4e` |
| `art/fmv/gag_shark_zoo.bik` | 2401332 | `f575e45ad7f86cca5d5dca33730c965cbc40558d43217772f663834fdc51be6e` |
| `art/fmv/gag_walrus_ngin_fused.bik` | 5296640 | `deaa306be775c92091374d7e91329174f92001b32f294570ed93595788ed3ec5` |
| `art/fmv/radical_intro_splash.bik` | 4349328 | `37f6df6732df5f6a14a2e5f56866a6cf7a3262be08a83b14a929facde74dbc99` |
| `art/fmv/solar3_shortcut.bik` | 9115784 | `ad77081e1034d59745c750262456f7f6b9f9fec19fae996c508b3d3700788556` |
| `art/fmv/vug.bik` | 4530568 | `4e434536e34d97c2114c54acc040b4c57b32e2817a73273725c45edb19290a7c` |
| `art/fmv/weenie_placeholder.bik` | 3463504 | `d1870441d5c0f0857d09601bf1257da938f2bc56024914bce5a78949d37b1b00` |
| `art/fmv/wil_nis_taking_off.bik` | 10883476 | `6e82c8e02509ce7064814435fbbcbdc0fa55cc49b1d3c1e8b205385d134eff47` |
| `art/fmv/wny_adventure_sandbag.bik` | 5226732 | `365d72689e8dcc43f10783f39ac3eb50d210819c63ef0d290c3d03ed10afcdf8` |
| `art/fmv/wny_dino_cow.bik` | 5912560 | `163e091404e68dae87432754055dd229e151a21850df07afae2cf70e87bd8074` |
| `art/fmv/wny_egypt.bik` | 7275260 | `b71033555388b2f9437954130103daf27f00e171045417c7ae29d1ecd008a08b` |
| `art/fmv/wny_midway_statue.bik` | 3371088 | `9dfb127ef580c5f4b6fb0d1e0eaec4c67b59e681fac8523a839bd01a8dd28a52` |
| `art/fmv/wny_princess_castle.bik` | 9715228 | `b8b4170bf5f736a9a600bc1e697b31d305f2ba8a06a36f2a01883a841b8babc4` |
| `art/fmv/wny_rocket_pad.bik` | 3399136 | `85b0bc227fc6f11d902aa1ad65dcef3290749045694ab6ab1e1cf83d0b8522a7` |
| `common/common.rcf` | 9604375 | `e26367c89e4a59f306d90e32e3a1beebd990ce81cc05ce6e41000dae60939b89` |
| `common/frontend.rcf` | 26309856 | `1600de786db579b133a7a825ee2dd193570c1a0f77ccd86879f87ef1a611e09f` |
| `default.xbe` | 3448832 | `5d3959120fbe079e12e0fdcb9afbaddcc9284af2a9102dd474bf6d6fa46c8578` |
| `dino/dino1.rcf` | 20722112 | `140a2b6c6b32d500d53c297a59e625e49d0987c505b5e4f5ceea65e0bf82b9c9` |
| `dino/dino2.rcf` | 14869800 | `22f32e155b48d2ec367653ab10e244258c34f90c27123774c453d1ec17f600be` |
| `dino/dino3.rcf` | 21183208 | `b85d54026e971e7919ee7bf9526c43b9b27f7869754309e9d71362d559042a52` |
| `dino/dinoa.rcf` | 15325584 | `e43392e7d678f550e89edaa6fd7749c7a36ca0baee9da3332c4d2fb433ac7ddf` |
| `egypt/egypt1.rcf` | 15928568 | `fc9968cf02ea52663e8be2d1cf94c6c6408d22a6a108941fe2a32c077e505482` |
| `egypt/egypt2.rcf` | 15169992 | `e5c5eef2bf59c24f2b162cab8a1ac91781cf02067fe03305e450fb34d6c8840a` |
| `egypt/egypt3.rcf` | 15643584 | `0180214790e9f9f0d97185801b14e5dcc651317d7c87db968eb234dc7e36c461` |
| `english.rcf` | 266811876 | `df327ffd8d0906134a14f929822bca7306dda4b7df399875d733a73e66f85679` |
| `fairy/fairy1.rcf` | 23580824 | `4c320185e1a8b0bc0a49310db82540cf316d09596e33fafd274cfa77a6e46b04` |
| `fairy/fairy2.rcf` | 15861384 | `7e506bea639cf1aba6e9461da65afbf82e9fbf53b4cec65c3602b12720d8bb93` |
| `fairy/fairy3.rcf` | 15983008 | `252b4fdb8ba4cf9c2fc7049d1e7134b626e88f7031047a1fa9842863b5f96e14` |
| `fairy/fairys.rcf` | 15009848 | `1e7e8e8b7743866bf70bec95be0ab47db5b20b5ae7c8148a0eba58e5d8004a20` |
| `img/dspimage.bin` | 23528 | `0b132460b85dae2b22a14daad421b68fde59e6b7c2d347034d9b62f86a26a7fa` |
| `onfoot/onfoot.rcf` | 43297536 | `e20b8437f481636ad62cf4689550f34379bd5a0142cbd49a027282be2a13d1c6` |
| `onfoot/onfoot1.rcf` | 48931256 | `75c42ab2eb51b9b8709c41a32ab8e8f0e91f628b2092871df26fa0b1e0160247` |
| `onfoot/onfoot2.rcf` | 31394556 | `9a811a512472961cc4d2ebce25c8f599b665e13ea9df12b13e352e2f49efb700` |
| `onfoot/onfoot3.rcf` | 42074400 | `494a31a7e104fe607da746f462cd3fae2c88c801555d08e98851e8ac3278c69f` |
| `onfoot/onfoot5.rcf` | 56055456 | `38d2295176b1a0620e5a9c500eba92f69aefe5b42fb445620ac89d6e8ec9abb6` |
| `onfoot/onfoot6.rcf` | 27748092 | `04fe21b8996e1c188fb807e5d5b6ac3a26cc20d41984e036601f64323fe4e9ae` |
| `solar/solar1.rcf` | 14522880 | `1170879d0f7502eecaec3638e2aa69b03033480e31e56e5c839fa64b3bd65701` |
| `solar/solar2.rcf` | 15680512 | `3da007c47201f40173a547f027572297fd100c843af962da9cf87838031b1f9f` |
| `solar/solar3.rcf` | 16450688 | `7d5ff52e2dd44b44d08aba5ae08e134eb0da08fef8edd94cd5fdb9634d76e749` |
| `solar/solars.rcf` | 14706456 | `f56bc3acebe4b3005a91284622f26b4cea08275204055e1c329c5ff748eddd77` |
| `sound/sound.rcf` | 494758868 | `e9cf5362e504e67f2a3699db2509732c8b403ea2707481a67aff863806a9c6b3` |

## Checking your files

Substitute your own paths in PowerShell:

```powershell
Get-FileHash -Algorithm SHA256 -LiteralPath 'C:\GameDumps\Xbox\Crash Tag Team Racing (USA)\default.xbe'
Get-FileHash -Algorithm SHA256 -LiteralPath 'C:\GameDumps\PSP\Crash Tag Team Racing (USA).iso'
Get-FileHash -Algorithm SHA256 -LiteralPath 'C:\GameDumps\PS2\Crash Tag Team Racing (USA).iso'
```

To inventory an extracted directory while retaining relative paths:

```powershell
$gameRoot = (Resolve-Path -LiteralPath 'C:\GameDumps\Xbox\Crash Tag Team Racing (USA)').Path
Get-ChildItem -LiteralPath $gameRoot -Recurse -File | Sort-Object FullName | ForEach-Object {
    [pscustomobject]@{
        Path = $_.FullName.Substring($gameRoot.Length + 1).Replace('\', '/')
        Bytes = $_.Length
        SHA256 = (Get-FileHash -Algorithm SHA256 -LiteralPath $_.FullName).Hash.ToLowerInvariant()
    }
} | Format-List
```

Compare sizes and digests with the tables. Investigate mismatches before using
a different executable with this build. The content importer checks disc
identifiers and writes member input/output hashes to ignored
`content/manifest.json`; it does not currently record or enforce these whole-ISO
hashes. Converted outputs are distinct from original source files.
