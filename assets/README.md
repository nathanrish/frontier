# Scanned assets

Places and things are made from Poly Haven sets by [pack_assets.py](../tools/pack_assets.py). [People](#people) and the [horse](#horse) are made by other scripts. Poly Haven publishes under [CC0](https://polyhaven.com/license): any use is allowed, including passing the files on, and no credit is required.

| Set | Used for |
| --- | --- |
| [weathered_planks](https://polyhaven.com/a/weathered_planks) | Walls, floors, posts |
| [roof_planks](https://polyhaven.com/a/roof_planks) | Roofs |
| [brown_mud_dry](https://polyhaven.com/a/brown_mud_dry) | Streets and bare earth |
| [sandy_gravel_02](https://polyhaven.com/a/sandy_gravel_02) | Desert and gravel |
| [withered_grass](https://polyhaven.com/a/withered_grass) | Prairie ground |
| [forrest_ground_01](https://polyhaven.com/a/forrest_ground_01) | Woodland ground |
| [rock_face_03](https://polyhaven.com/a/rock_face_03) | Cliffs and stones |
| [pine_bark](https://polyhaven.com/a/pine_bark) | Tree trunks |
| [wooden_crate_02](https://polyhaven.com/a/wooden_crate_02) | Crates |
| [wooden_barrels_01](https://polyhaven.com/a/wooden_barrels_01) | Barrels |
| [shrub_03](https://polyhaven.com/a/shrub_03) | Leaves of oaks and shrubs |
| [grass_medium_01](https://polyhaven.com/a/grass_medium_01) | Grass tufts |
| [namaqualand_boulder_02](https://polyhaven.com/a/namaqualand_boulder_02) | Boulders |

The pine boughs in the foliage image are drawn by the script, not scanned. The `trees` images are pictures of the game's own trees, made by [picture_trees.py](../tools/picture_trees.py) from the foliage image. Its first lines say how to run it.

- `materials/<name>-color.jpg`: colour, 1024 pixels square.
- `materials/<name>-detail.jpg`: normal x, normal y and roughness, 512 pixels square.
- `materials/<name>-alpha.png`: the cut-out shape of leaves and grass.
- `models/scanned.bin`: crate, barrel, boulder and distant boulder, with far fewer triangles than the originals.

## Making places and things again

Download the 1K glTF version of each set into its own directory, with the file names below, then run the script. It needs Pillow and numpy. If the printed averages change, copy them into [scans.wgsl](../engine/graphics/shaders/scans.wgsl).

```powershell
python -I tools/pack_assets.py <download directory> assets
```

MD5 checksums of the files used, downloaded on 24 December 2026:

```text
5d7c9e7088bfa54490ba03ba15b660d8  weathered_planks/Diffuse.jpg
119541f6b143f21f0a6e9774e9208905  weathered_planks/nor_gl.jpg
54f44833fd158b22c3419d416debc113  weathered_planks/arm.jpg
5974b88403aa1b35fca528936ef9ce63  roof_planks/Diffuse.jpg
8f60e3f4aa04181d4f199df4618cd3d0  roof_planks/nor_gl.jpg
a8a8f85421d92b33ba0bc77ba35dc7bb  roof_planks/arm.jpg
0c0ad82fec60f091690c69c23657cb74  brown_mud_dry/Diffuse.jpg
a842517bea5187ccbceb69fd26629d1e  brown_mud_dry/nor_gl.jpg
937b4aa85665324b811deb7a2b787ffd  brown_mud_dry/arm.jpg
e8f0496f1e0e923514470171de033bf9  sandy_gravel_02/Diffuse.jpg
a0174cc069d02b825b546d8547b4a49a  sandy_gravel_02/nor_gl.jpg
1fef9778c9be98b81bb30a69437ec1da  sandy_gravel_02/arm.jpg
a6e00946839a9ab1975457ae4a39823b  withered_grass/Diffuse.jpg
1d86c19a4dd4826eeb6db9653f8736bb  withered_grass/nor_gl.jpg
d6c0f0249d24003e7aa32caf66f669e2  withered_grass/arm.jpg
236e7d928f5e357a194fd92de189cbe4  forrest_ground_01/Diffuse.jpg
ba4265df25aea293913d004b69ef9ab0  forrest_ground_01/nor_gl.jpg
0bca8bef07d3c48faea4aae3fac9a757  forrest_ground_01/arm.jpg
e4c34abb1aad5befe12754fad507147a  rock_face_03/Diffuse.jpg
cbd30858439ece391480c5e67e09de89  rock_face_03/nor_gl.jpg
351c58daba868568fb5a191194aa5302  rock_face_03/arm.jpg
7bb38cccfc647aeaf2f5b6488c815e75  pine_bark/Diffuse.jpg
7b971070fc986e517b5d2795cec0f4e0  pine_bark/nor_gl.jpg
8f47278dc2643509cd1f9d9268214097  pine_bark/arm.jpg
a69eb62fd20e6badb6bb56f052930e06  wooden_crate_02/model.gltf
45bca8f49da9d541e06bc926ab001c81  wooden_crate_02/textures/wooden_crate_02_diff_1k.jpg
a7537612dbfb7fd25e756074eec5624e  wooden_crate_02/textures/wooden_crate_02_arm_1k.jpg
08d98507231cdeda1070d1a2d0646254  wooden_crate_02/wooden_crate_02.bin
314226b31765168cd8070898f8a7e18e  wooden_crate_02/textures/wooden_crate_02_nor_gl_1k.jpg
1228b95423a5430d74d238284fad724e  wooden_barrels_01/model.gltf
21e88f8d945b0a3b6861debe9db58a9f  wooden_barrels_01/textures/wooden_barrels_01_barrel02_nor_gl_1k.jpg
20a7bccad7bf899a8a4b18c73cd74dc9  wooden_barrels_01/textures/wooden_barrels_01_barrel02_arm_1k.jpg
19e643936381b9ff0b5d3a17f41f590f  wooden_barrels_01/textures/wooden_barrels_01_barrel01_arm_1k.jpg
1f580f7f8ce6fa21694c6048bad318c4  wooden_barrels_01/textures/wooden_barrels_01_pieces_nor_gl_1k.jpg
6c1dbd45bc5f0b1e726a7343fae0fbdb  wooden_barrels_01/wooden_barrels_01.bin
21c030448f574a298f22a7edd2b5e176  wooden_barrels_01/textures/wooden_barrels_01_barrel01_nor_gl_1k.jpg
9469a5822acae4616d98ca5fc2af97d2  wooden_barrels_01/textures/wooden_barrels_01_pieces_diff_1k.jpg
8387b4843c9331f8dd7935a5034d3d38  wooden_barrels_01/textures/wooden_barrels_01_barrel01_diff_1k.jpg
5b3f9026ba99f55e3f9397e2e8818945  wooden_barrels_01/textures/wooden_barrels_01_barrel02_diff_1k.jpg
4dc69d91b60da91029acf8e0706e4b33  wooden_barrels_01/textures/wooden_barrels_01_pieces_arm_1k.jpg
2c1ef10ff17e23f81d29c851d1409c9a  shrub_03/model.gltf
c26c6ed23b0034664eab5a0e3ee00f6a  shrub_03/shrub_03.bin
67faf4c5c213589b41a3bd18d378fa7d  shrub_03/textures/shrub_03_arm_1k.jpg
5da9190b7c2837a9e209a3fe774dba3c  shrub_03/textures/shrub_03_diff_1k.jpg
38956b2171644cfefda2ef542e055100  shrub_03/textures/shrub_03_nor_gl_1k.jpg
28dd8247f3faa749bf87a0b84be01e7e  grass_medium_01/model.gltf
fcf43dd1253f56e4c361079f34155c37  grass_medium_01/textures/grass_medium_01_nor_gl_1k.jpg
6b18ed50d776fd20c1304d9994bd764e  grass_medium_01/textures/grass_medium_01_diff_1k.jpg
37ed2730a507b681af2e9f9f7ef3ae5e  grass_medium_01/textures/grass_medium_01_arm_1k.jpg
e0527a0561c2dae5b7b5c1b478d8c6bf  grass_medium_01/grass_medium_01.bin
0730814e31f50e85defd7b8833a02070  namaqualand_boulder_02/model.gltf
aa8f2212633a07a7e9a805e90977f4fd  namaqualand_boulder_02/namaqualand_boulder_02.bin
afe526a6ff3161fd748834455f24fba4  namaqualand_boulder_02/textures/namaqualand_boulder_02_nor_gl_1k.jpg
e55ce7ca61d88db276528e7097a21a47  namaqualand_boulder_02/textures/namaqualand_boulder_02_arm_1k.jpg
155c01a1e90b8e2a52b287ada98c52d0  namaqualand_boulder_02/textures/namaqualand_boulder_02_diff_1k.jpg
```

## Horse

`models/horse.bin` comes from no outside source. [shape_horse.py](../tools/shape_horse.py) makes it from numbers in the script. It needs numpy, and takes about a minute and a half:

```powershell
python -X utf8 -I tools/shape_horse.py assets
```

## People

[pack_people.py](../tools/pack_people.py) makes five dressed people, and [pack_player.py](../tools/pack_player.py) the body and wardrobe of the player's own character, from two sources:

| Source | Licence | Used for |
| --- | --- | --- |
| [MakeHuman](https://github.com/makehumancommunity/mpfb2) body and shapes, and its [asset packs](https://static.makehumancommunity.org/assets/assetpacks.html) | CC0, see [its licence](https://github.com/makehumancommunity/mpfb2/blob/master/LICENSE.md) | Bodies, skin, eyes, hair, clothes, shoes |
| [CMU Graphics Lab Motion Capture Database](https://mocap.cs.cmu.edu/), as [BVH files](https://github.com/una-dinosauria/cmu-mocap) | Free to use, also in products that are sold. The recordings may not be sold on their own | Movement |

> The motion data used in this project was obtained from mocap.cs.cmu.edu. The database was created with funding from NSF EIA-0196217.

Hats, scarves, the waistcoat, beards, dust and wear are made by the script. Some pieces in the MakeHuman packs name the AGPL in their own files, among them two beards and three pairs of boots. They are not used. Check the header of each `.mhclo` file before adding a piece.

- `materials/person<n>-*`: clothes, hat and hands of one person.
- `materials/heads<n>-*`: faces and hair of two people, side by side.
- `player/`: the player's character in pieces. `.bin` files hold a piece's mesh and how it follows the body. `-shade` images hold light, and how much of a second colour there is, `-marks` transparency and colour regions, and `-detail` relief.
- `models/people.bin`: bodies in two levels of detail, with skin weights, skeletons and movements.

To make them again, put the sources in the directories below, then run the scripts. They need Pillow and numpy. The first takes about a minute, the second about five.

```powershell
python -X utf8 -I tools/pack_people.py <download directory> assets
python -X utf8 -I tools/pack_player.py <download directory> assets
```

- `mpfb/`: `3dobjs/base.obj`, `rigs/` and `targets/` from `src/mpfb/data` in the MakeHuman repository.
- `cmu/`: the recordings 07_01, 13_11, 16_35, 18_08, 19_08, 40_10 and 79_02.
- `packs/<name>/`: the unpacked asset packs, without `_cc0` in the name. MD5 checksums:

```text
e7fb9e4760aae50c910045c74e7fce66  makehuman_system_assets_cc0.zip
bd629461c8214dbd3cc431a35496eb40  pants01_cc0.zip
0904e1dc2047840a02a85aec88f3e24e  shoes01_cc0.zip
42a022aaceb87fa40f525d6e213905cc  skirts01_cc0.zip
16538c186d25bdaf585288bfec95ec55  suits01_cc0.zip
```
