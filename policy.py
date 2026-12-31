"""Offline successor authority validator. This is not a runtime service."""
import hashlib,json,pathlib,re,sys,tomllib
if sys.flags.optimize: raise RuntimeError('optimized Python forbidden for authority validation')
PARENT_MANIFEST='53cf494b069dd48e2c2ae0a8bac447b8499e34340557089423c75d44ef31391e'
HISTORY_SHA='4ebd46c2cc2d3727186adf51b0d68f6f27e2f1864a56bdc92e3b9d771b683a41'
AMENDMENT_SHA='e6120a782d0a713f287933f9bac02a3d2b36d4fa2ff21f33c6a7cbfd07c7ceb6'
BUILD_SHA='b12c55860ab938aaedb8206f153e72ad8e6df7b4ba4e54a0e4649de6ff31f4ce'
WRAPPER_SHA='766004ae7719c90310d07414e668cef53c6519df7b08e77adb3336d19424a111'
BASE='f8f53a55cc935c9a61e902fc7e2c5130ca9b68a0'
PARENT_RESULT='128ebba2be5b169db171517a5208a623ecf01c00de08a283bb88191b03ad2a27'
ROLES=['ELPIS LLM COMPUTES AND COMMUNICATES','GEODOME ORGANIZES AND TRANSPORTS','CGC ADAPTS AND LEARNS','ECS_C REMEMBERS AND BINDS EVIDENCE AUTHORITY','RUNTIMECORE GOVERNS EXECUTION','FMS MATERIALIZES RESOURCES']
INVARIANTS={'mutable_operational_state':'VOLATILE_ONLY','autonomous_storage_writes':False,'swap_spill':False,'persistent_journal':False,'implicit_checkpoint':False,'disk_weight_mutation':False,'unbounded_growth':False,'session_genesis':'FRESH','model_commit_authority':False,'network_process_creation':False,'shared_writable_mappings':False,'offline_development_separate':True}
LIMITS={'cells':1024,'evidence_records':1024,'evidence_links':4096,'host_session_entity_capacity':16,'host_ticks':65536,'model_attempts':4096,'operator_commands':4096,'pending_proposals':1,'queued_replies_per_lane':1,'max_payload_bytes':2308,'max_packet_bytes':2312,'poll_max_ms':100}
CLAIMS={'native_core':'PASS_CR7_P3A','warm_ram_residency':'PASS_NONMOVING','independent_mock_execution':'PASS_MOCK_ONLY','runtime_model_loss':'PASS_OBSERVED_PROCESS_LOSS','actual_neural_inference':'NOT_TESTED','neural_augmentation_utility':'NOT_TESTED','geometry_advantage':'NOT_ESTABLISHED','collective_learning':'NOT_TESTED','fms_generic_allocator':'NOT_IMPLEMENTED','fms_immutable_assets':'NOT_TESTED','production_enrollment':'NOT_IMPLEMENTED','model_authentication':'TRUSTED_SUPERVISOR_CAPABILITIES_ONLY','host_reconnect':'NOT_IMPLEMENTED','deployment':'NOT_AUTHORIZED'}
ARCHIVES={'libcr5_production.a':'1ce3589231d06cc3c3dd7ce094d98049e87a458e3aa17195317b73eee7ab6498','libcr6_protocol.a':'24b2f1bbe9a290b9d43ae3cb45bb3f04ec88c90571ae5eb6f8ce52beac642265','libcr6_ipc.a':'43ce26e1d07a60f709eef4d43672fb33ceb456dc1f730197c9935ff7ffa05695','libcr6_ipc_guard.a':'76bf8d44370a220140574f0d5f01669779d3bcb21804fe9b9c8a07dffdc1c054'}
REMOVED={'native/runtime/src/'+n+'.rs' for n in ('ffi','fuel','substrate')}
META={'ELPIS_SYSTEM.json','README.md','docs/ELPIS_MISSION.md','docs/AMENDMENT_4.md','source.sha256','build_standalone.sh','build.sh','policy.py','public_export_allowlist.txt'}
EXTRA={
    'LICENSE': 'c71d239df91726fc519c6eb72d318ec65820627232b2f796219e87dcf35d0ab4',
    'LICENSES/Apache-2.0.txt': 'c71d239df91726fc519c6eb72d318ec65820627232b2f796219e87dcf35d0ab4',
    'LICENSES/DS4-MIT.txt': '4a8a1358f5b048627d71e4988de0bafd386f4988991929629e6cb9e29b7b9b2f',
    'LICENSES/DeepSeek-V41-MIT.txt': 'f2c6c602815669d292889e5be8c802f2ed950653b77999b1584e8e6aed25d040',
    'LICENSES/DeepSeek-recipe-MIT.txt': 'ebb4f09972aee8608be255debaf78451a68e95c290f55c240dec2ecfa16ea6be',
    'LICENSES/DeepSeek-tokenizer-MIT.txt': '6e4c38e1172f42fdbff13edf9a7a017679fb82b0fde415a3e8b3c31c6ed4a4e4',
    'LICENSES/DeepSpec-MIT.txt': '474817ff0d848f0d44cea7f5ac0b488fe74f599f2a656476a94f215e5e4094c7',
    'LICENSES/MULATTICE_MIT.txt': '1126322e2cc8d165adc4c792eeb195717de2bcc7b39be1ce77959d78e87ef685',
    'LICENSES/PROVENANCE.md': '0306e9c5788fd9c26f2a66bb8e2094400461bcc1963cfbde22ef448b55981c2f',
    'LICENSES/cgc/LICENSE': 'c71d239df91726fc519c6eb72d318ec65820627232b2f796219e87dcf35d0ab4',
    'LICENSES/hexaflake/LICENSE': 'c71d239df91726fc519c6eb72d318ec65820627232b2f796219e87dcf35d0ab4',
    'LICENSES/hexaflake/NOTICE': '7349216806d083f687ccb94fdba9738f20663e2fb5248084fc3e488178235ae3',
    'LICENSES/hexaflake/licenses/CPython.txt': '78b12c3a81360b357002334f0e70ea0e92eebf7a9b358805c03c48484945f3bb',
    'NOTICE': 'b0ad3905c694a7283e1778b1e61f44c3b70dbf0dbaa614eca5d6805f68a69b95',
    'docs/PUBLICATION_CANDIDATE.md': '0031f3eb0eb6032879f8424e337c6432140f8822ea7be414ad3ce37faac88cfb',
    'docs/provenance/CR6/NOTICE': '2a38179b5b97b3dc4e74d399b6a2c21bff330fbbff358a7ccf160b7b61da9144',
    'docs/provenance/CR6/native/ECS_C/enrollment/PROVENANCE.md': '5889f74709894f697241e18c83f762039de579d75eadde1eff636bdb097d727c',
    'docs/provenance/CR6/native/cgc/POOL_PROVENANCE.md': '5e0e0c753acfda140e9f8bb31918887d39e7dccf6dad7796149e86f8c8f0af6e',
    'docs/provenance/CR6/native/cgc/PROVENANCE.md': '664f46f7d1017dc5128d4d00b9cad373265e0404bafead708dd459d9f268c6ae',
    'docs/provenance/CR6/native/geodome/PROVENANCE.md': 'ec5661df10d5a23f53cffdb33dc4c0430786403050a8033378d2f183cc910c08',
    'docs/provenance/CR6/native/geodome/scheduler/PROVENANCE.md': '1d693bdc8edeb02e1c3e40d0fbcc7ffea5d1bf80f562dc77fe00fe798ed7ef27',
    'docs/provenance/CR6/native/geodome/state/PROVENANCE.md': '3d95f8559054b2d71be2f740cf89927f7031c10ff4aaf2c3ce028994212b5e3b',
    'docs/provenance/CR6/native/runtime/cognitive_binding/PROVENANCE.md': '2865a7c0f50f00e2849cd22496f2b06d6f6b755e610054085cff74f9799ae9c4',
    'docs/provenance/CR6/native/runtime/cognitive_transaction/ADAPTATION_PROVENANCE.md': '0820b2e55525b47706342d850a58079ac7661f4e3683a85ffac85487b9e240c4',
    'docs/provenance/CR6/native/runtime/cognitive_transaction/COUPLED_PROVENANCE.md': '805cce8f0184dff3946b66ce563b1db02145f991e77b80f692c2236dce3a7564',
    'docs/provenance/CR6/native/runtime/cognitive_transaction/PROVENANCE.md': 'ac75725a5a91ac8f2c57750cce401ea344357d1bbb486b94c798c2cc8c1e87b1',
    'docs/provenance/CR6/native/runtime/cognitive_transaction/TRANSPORT_PROVENANCE.md': '0a15aad153e248d7c4113b14e702bd4924cf9ed2410071f335d6bd446da2f093',
    'source/native/H_ECS/include/elpis/hecs_typed_admission.h': '0ca770099621e23ecbe57aa90de0fd93b4df4e16121d938754b213ec0534f85e',
    'source/native/H_ECS/src/hecs_typed_admission.c': '3855cb1fa7f7c71dbb8ba49fe264b8b36e4f4c012fc1f6b0713164ea51d11568',
    'source/native/H_ECS/tests/typed_admission_qual.c': '81d5ff22c7705143debfa0c18951440790f28bf0408c1cf9e2e7a3500b0fe463',
    'source/native/nanoGPT/include/elpis/nanogpt_native.h': '507ec764adaf7433d4774f221de7b3766fb1afb45796b45750c38bab812a1738',
    'source/native/nanoGPT/src/nanogpt.c': '21e070870244bb15a53668241a2b2b5c1f115c1dfa9dc4128d4b717a290c68a7',
    'source/native/nanoGPT/src/nanogpt_native.c': '6736e67a38ffa1e133a606faa610f5d74a6b027aecdc08d0608fc03da4dc5c2a',
}
EXTRA.update({'docs/BUILD.md': '05f5c5e89af515c9c28dfc62ff760dabc76c7b9c4649d8251f0c3a64ba72ce7a', '.github/workflows/native.yml': 'ceaf564bf1bdb6486609ee1f154c320d0cec36d585e4449ab09484c3cb8eaad9'})
EXTRA.update({'NOTICE': 'b0ad3905c694a7283e1778b1e61f44c3b70dbf0dbaa614eca5d6805f68a69b95', 'CONTRIBUTORS.md': 'bce3894fadae513ee9d12cec4a5abb0901255ac23aa4fedc4b06890ad9dc8f47', 'LICENSES/NATIVE_PROVENANCE.md': 'd105baaa48a45dbbe4c140a81762ac43372201e59647a939432733d3fe5aa725'})
# H_ECS_R0_PUBLICATION: standalone qualified source.
# Not part of the pinned successor production build.
EXTRA.update({
    'source/native/H_ECS/README.md': 'c725b5a95b7e037ce94aaf641ddbea07b745b00f734e6c6a3cb4f2f8fd49f090',
    'source/native/H_ECS/build.sh': 'dba520e9d63dd4771187f4f748f19d21770cd8da2cf8ad81cd3825f538d500ac',
    'source/native/H_ECS/docs/ARCHITECTURE.md': 'd61870e34415d4cc708e5fd97bbe03b72fba4932260638be80cb50e7aa7696fc',
    'source/native/H_ECS/docs/QUALIFICATION.md': '65cf9eb3f7b44678732ed6cca834aacb29958a5f916a03a83a24855e8edb7def',
    'source/native/H_ECS/docs/QUALIFICATION_SCOPE.md': '46584f88a5c3d545cc1eea8b92abe652fde4ede03d5679a9d5a41d592de44fe2',
    'source/native/H_ECS/docs/R0_QUALIFICATION.md': 'c29277220d06aa09a929b93d01e7b35f5b9b771a0a5448fa95dccbdb3b81da29',
    'source/native/H_ECS/docs/SOURCE_MANIFEST.sha256': '10c8920919304e71df2d2df683f8d418249741017aaf500ef4607c002344c0d7',
    'source/native/H_ECS/docs/TEMPORAL_FACULTIES.md': '4203c85ffcb3b9540c99c770dd48c976a3dbc6aa4bbfa68766ae4b477cabac4e',
    'source/native/H_ECS/include/elpis/hecs.h': 'acf406c5ce612c9d792afdcc8f0710cfbac9d6b632dc2c60ecc9f2012192264f',
    'source/native/H_ECS/include/elpis/hecs_admission.h': '1f062d0499bb6af0940a69cbd09b4e35aa19c04c73c6c799a88e8e2b5f635901',
    'source/native/H_ECS/include/elpis/hecs_bound.h': '195d7d2bf7b297cbf99a92f58bd9e09c1bb8a658806cdbad16f6efa9452dbc01',
    'source/native/H_ECS/include/elpis/hecs_compact.h': 'e494f5039de4108d2dd104d4d3a27179011e899aa2fa38d022bfcd765943fa2e',
    'source/native/H_ECS/include/elpis/hecs_control.h': 'ba0d0a949fde3a1ddef8e88036f3dfd5a6f8204da94453c4a6c6833b2eec17ca',
    'source/native/H_ECS/include/elpis/hecs_identify.h': '654bcc46f5e5d29a2dfa532087be29c122567942cf3367efe4be42b1d647fc97',
    'source/native/H_ECS/include/elpis/hecs_prospect.h': '603c02c56f2ac904eec794cc81cf6701acf3db3237aaefba1a475eed14a5d530',
    'source/native/H_ECS/include/elpis/hecs_publish.h': 'ee648e475d6b945c7192a22a11f242671ab13b62ed2cdfef10ee25e3d251bf29',
    'source/native/H_ECS/include/elpis/hecs_temporal.h': 'a2143392f8260b0d864c80500b53d88e92fc88b2449c0693f5e200849dfd3284',
    'source/native/H_ECS/src/hecs.c': '6b67d6f104c229eb6ae4d5ad6f0b9b37d147a635108c4b5de435a647960a5e39',
    'source/native/H_ECS/src/hecs_admission.c': '20c2fdf371fac59bcf58504dc2dc0046a02d39ea04225ac103e41bbd140e870d',
    'source/native/H_ECS/src/hecs_bound.c': 'd305475a16e525b5e71be59064df2a8b281815f41edc63edeb90921d4eca57de',
    'source/native/H_ECS/src/hecs_control.c': '017fdea283d82f518426ac83c9498ab9b48bdd46d8350f4f43f93b35b3ff3fe6',
    'source/native/H_ECS/src/hecs_identify.c': 'a116935983c28b5eb43e4a7254e0fbb83c50ab548e0352849e1417efc5cbe094',
    'source/native/H_ECS/src/hecs_prospect.c': 'bf9189d9976a9260b837c45eed05f33f6a3204911e752379c2256e23f02ba024',
    'source/native/H_ECS/src/hecs_publish.c': '398b75c95a116154c548bc2d83375c5906c76df097f12f6d5116a09bc575dff2',
    'source/native/H_ECS/src/hecs_temporal.c': '527568d3f1d7589a9bfd21a300302ece28b3e51a69425c118077e3fb9baeac4a',
    'source/native/H_ECS/tests/admission_qual.c': '3acd479479105690095c7e5045251ffb50a8f1b6a237fbc9e3c92bd7efdfaf6f',
    'source/native/H_ECS/tests/bound_qual.c': 'e0c6c9947f65cdfb10419ea2d5586a1871bd13959a95093a4b1f1c6e6fcef77b',
    'source/native/H_ECS/tests/composition_qual.c': '9ddbab3141b716ca3e31676cfe26b051682e2d8ff1236adc21bdea1c98a1acdc',
    'source/native/H_ECS/tests/controlled_reference.c': '3797a185589dc92dafa2d702cd5baafb0d5f32fec2f9a7fa707ca9ddb9846a34',
    'source/native/H_ECS/tests/planner_qual.c': 'ee2be8acceb4d57847341829bbf53f0ccf325f7b77aefd937b704ce95bef9536',
    'source/native/H_ECS/tests/prospect_qual.c': '83e42e64f8e6400386581cc3bf14dbde3647c3bfdb8980505c66ca3ba8418765',
    'source/native/H_ECS/tests/temporal_qual.c': 'd6ed6d33d0db959ef97a73da1804eb8219f6c33c3d36cf364a66783a4db7c5bc',
})

# NANO_GPT_CRS_R0_PUBLICATION: standalone experimental native component.
EXTRA.update({
    'source/native/nanoGPT/README.md': 'a4cfd100c403dccb0a325634fdd36f724d64618a067f125bd45e3e0d180f2061',
    'source/native/nanoGPT/build.sh': 'ddc1379d2ecc7be98b90d8480b0de8d10a870b3d4ebd28be777c0a04d83767c6',
    'source/native/H_ECS/include/elpis/hecs_funnel.h': '3625800f13997a45465bc46da4eb307adc8b94e6781ffc82024a4422ee3f28a7',
    'source/native/nanoGPT/include/elpis/nanogpt.h': 'eb6d07468045142ad6d01479880f7dd1f5a36e2f6e04072555436eef35726b4e',
    'source/native/H_ECS/src/hecs_funnel.c': '5158d0b00a33b8db28e49db9ad150f46c59ced9c171cdee022f226184264bdfb',
    'source/native/nanoGPT/src/nanogpt.c': '21e070870244bb15a53668241a2b2b5c1f115c1dfa9dc4128d4b717a290c68a7',
    'source/native/H_ECS/tests/funnel_qual.c': '0506dc5aae57f27ac65b41c17d11d3758040a7c14784cd0491b8b6f1c750f49c',
    'source/native/nanoGPT/tests/nanogpt_qual.c': '8b486b3962347905939a3d55e33252b6c643cdd7528e0a37cbfdb652abc3ebe4',
})

# GPTMONODROMY_M2: production inputs are in source.sha256; supplementary qualification artifacts remain pinned.
EXTRA.update({
    '.github/workflows/gptmonodromy.yml': '95cb122f4891bdabab5b1d1c44897c53e5bb49c68bde63ef4d48a2b838547ce3',
    'source/native/GPTMonodromy/README.md': '76db51310849a43944236c6b13fd86b0a21f1020c7b0455431d68ef84f82bc10',
    'source/native/GPTMonodromy/docs/M0_PROFILE.txt': '56817fabd34f5e352bc20533a0824fe910688664749486ce85f6daeda519c04c',
    'source/native/GPTMonodromy/docs/M0_RESULTS.md': '713e81718c0e6bef487334862b71e69fa59b4962b8aed410c738060712aa4809',
    'source/native/GPTMonodromy/run.sh': '1d0f3defda709f0b75146e7aa72e2273ab6b79bef78231b205217d8a4e744c9a',
    'source/native/GPTMonodromy/tests/audit.c': '6690a4078aaf587021085ca9feea6acb5f81ee33ac335f1e2ce5fdc1035b4717',
    'source/native/GPTMonodromy/tests/bench.c': '410866ac41e2c62494769c8b2067e2269b37b70e48594094f374c65db43eb8da',
    'source/native/GPTMonodromy/tests/check.sh': 'f360f86f188c29acc3a2e67dd44e5d418fdd16d70e2e33b4833a7f7272e84cf6',
    'source/native/GPTMonodromy/tests/oracle.py': 'c3462278b18079d94195c9f5df65f06f14aecb7e00d9c1a8d1b92780e9ffd3db',
    'source/native/GPTMonodromy/tests/owner.rs': 'e5533d480378624b7f3d3efeb8292e021cf420298261a5736cdeac56c54aefd6',
    'source/native/GPTMonodromy/tests/sanitize.sh': 'ab77bdcf57ebda1b8de020a8e251512b502984d2ca3b3b9a4a594743e8f93892',
    'source/native/GPTMonodromy/tests/verify.c': '283168ec5ec6592cb6c6d4fd2d6167f8b884e07ef81a39b25faeeffab5c3f1bd',
})

EXTRA.update({
    'source/native/Geodome/context/include/elpis/geodome_context.h': '2369292859870e8835ead21819ba186d5d05ef329edfd111b5b1fc6cf33bbf4e',
    'source/native/Geodome/context/include/elpis/geodome_context_geometry.h': '80aa03b1b3c0ab23a9e44ea3517ee2684a3ed8bf3d9ba4eed0fc643b8c3cd3a5',
    'source/native/Geodome/context/src/geodome_context.c': 'ae2d50e90dce6d53a284b4977b30b4000de5fa44ed465c17d5e72c7d1a326cac',
    'source/native/Geodome/context/src/geodome_context_geometry.c': 'ce55ada698c8ecb467ae7398c5e1ed3fb9684a56ec5ed70e35e923f54f667d7f',
    'source/native/Geodome/context/tests/batch.c': 'a05f7c9f05c774684f99154e8c3617d2341bda476dfa59f4d35fa128387a115c',
    'source/native/Geodome/context/tests/faults.c': '747747e273c5ecf7a2b8598128595dd65ebb87ec2b20f3b848d4ce2c7c565e75',
    'source/native/Geodome/context/tests/generation.c': '74406de40469f68b168d4273b89a8a46227d04a38f536f48b0869ca39b62135a',
    'source/native/Geodome/context/tests/geometry.c': 'c71638c4e3071c74f4313c4a4d6ec0c8744db24369e2b75e826156e0d55c49b6',
    'source/native/Geodome/context/tests/qualify.c': '296baab03bbc1cd80788ee4d4f708d576ef4bab38e27b889cf6c37039bbec9b4',
    'source/native/Geodome/docs/G0_ADDRESSABILITY.md': '7e3f8dffcdc295cd7dd39e43c1beb13068aba04dc6b66fc336923751e7f5d9da',
    'source/native/Geodome/sparse/tests/adjacency.c': 'd77941780f3cd351f5ece88be42e906783fc7210ae154ff80b79ea791ed4c96d',
    'source/native/Geodome/sparse/tests/edge_rank.c': '7966c05901ef51c1ade9e41f7778c640a0389102a06abcf5d6ab7b123393cd98',
    'source/native/Geodome/sparse/tests/embedded.c': 'dbf29ca39694d032fe19394fa10e637274880937e6e4b3f7cbeaa60c04b6c31e',
    'source/native/Geodome/sparse/tests/image_generate.c': '48e7a8a5ae63f819cb61b99601b0c8de7abc63c5c42ba88baf30fb233882cdcc',
    'source/native/Geodome/sparse/tests/image_standalone.c': 'be113ef1e1e6dbb35edb6d87ac62643caffed24892fc31f8132684497317f8e8',
    'source/native/Geodome/sparse/tests/ownership.c': '06e7a7d05cdfe7ef69f22381b02ef2c32056f794983079ef2130c689fc383067',
    'source/native/Geodome/sparse/tests/packed.c': 'a0bb95728cea4e1d565d548d81e8dd64f627807d3392be3628cc9a78b07dd65c',
    'source/native/Geodome/sparse/tests/procedural.c': '76b5e9133dc80ec5b63d981330e154ea8a85938108536c09753e676e7c5f48ee',
    'source/native/Geodome/sparse/tests/unified.c': '3596b184b3a97dc04240505db1591f4b52f220c6e6aa8bbebd059579194f54bf',
    'source/native/Geodome/sparse/tools/generate_embedded.py': 'cc5cafadc1fe6afb7a099b0e5a747d2c30552ed56915b76908e9a78228ccfa14',
})


# GPTMonodromy foundational publication authority.
EXTRA.pop('source/native/Geodome/context/include/elpis/geodome_context.h',None)
EXTRA.pop('source/native/Geodome/context/include/elpis/geodome_context_geometry.h',None)
EXTRA.pop('source/native/Geodome/context/src/geodome_context.c',None)
EXTRA.pop('source/native/Geodome/context/src/geodome_context_geometry.c',None)
EXTRA['docs/GPTMONODROMY_FOUNDATION.md']='307490edcbdefbcb1cf9908b01d7af6e6410c69dbe1cc6fa72e398597a4d7bb9'

def sha(b):return hashlib.sha256(b).hexdigest()
def digest(p):return sha(p.read_bytes())
def manifest(b):
 out={}
 for line in b.decode().splitlines():
  h,p=line.split('  ',1);q=pathlib.PurePosixPath(p)
  assert re.fullmatch('[0-9a-f]{64}',h) and not q.is_absolute() and '..' not in q.parts and str(q)==p and p not in out and '\\' not in p,(p,h)
  out[p]=h
 return out
def files(root):
 out=set()
 for p in root.rglob('*'):
  assert not p.is_symlink() and (p.is_file() or p.is_dir()),p
  if p.is_file():out.add(p.relative_to(root).as_posix())
 return out
def component(p):
 if p.startswith('native/FuryanLocusOracle/'):return 'furyan_locus_oracle'
 if p.startswith('native/GPTMonodromy/'):return 'gptmonodromy'
 if p.startswith('native/nanoGPT/'):return 'nanogpt'
 for pre,name in [('native/GPTMonodromy/','gptmonodromy'),('native/nanoGPT/','nanogpt'),('native/H_ECS/','hecs'),('native/Geodome/','geodome'),('native/CGC/','cgc'),('native/ECS_G/','shared_cubic_math'),('native/ECS_C/session/','session'),('native/ECS_C/enrollment/','enrollment'),('native/substrate/','shared_hash'),('native/runtime/model_protocol/','model_host'),('native/runtime/','runtime_core')]:
  if p.startswith(pre):return name
 raise AssertionError(p)
G0_ADDRESSABILITY={
 'logical_byte_capacity':10000000,
 'topology_backend':'SPARSE_EMBEDDED_V1',
 'topology_payload_bytes_darwin_x86_64':720360,
 'provisional_page_bytes':1024,
 'full_directory_metadata_bytes_darwin_x86_64':240288,
 'combined_metadata_bytes_darwin_x86_64':960648,
 'context_directory_owner_integration':True,
 'payload_lease_qualification':False,
 'harp_integration':False,
 'qualification':'DARWIN_COMPONENT_AND_HISTORICAL_REPLAY',
 'hosted_ci':'REQUIRED'
}

def model(rows,history_sha,amendment_sha,build_sha):
 groups={}
 for p in sorted(rows):groups.setdefault(component(p),[]).append(p)
 return {'schema':'elpis.successor.system.v1','identity':{'name':'Elpis native cognitive substrate','profile':'SUCCESSOR_PUBLIC_SOURCE_CANDIDATE','publication':'SOURCE_EXPORT_AUTHORIZED','legacy_abi_v8':'SEALED_CR6_COMPATIBILITY_ONLY','model_wire_abi':1,'operator_wire_abi':1},'authority':{'legacy_commit':BASE,'parent_result_sha256':PARENT_RESULT,'source_manifest_sha256':PARENT_MANIFEST,'historical_mission_sha256':history_sha,'amendment_sha256':amendment_sha,'build_declaration_sha256':build_sha},'mission':{'division':ROLES,'neural_dataflow':'independent frozen model inference; optional asynchronous proposals and reads','native_dataflow':'guarded pipe capabilities -> serialized dispatcher -> metered native transaction -> ECS_C evidence and Geodome/CGC state','amendment_3':'PRESERVED','amendment_4':'OPERATIVE_SUCCESSOR_DEV_PROFILE','legacy_profile':'PRESERVED_SEALED_CR6'},'invariants':INVARIANTS,'geodome_addressability':G0_ADDRESSABILITY,'gptmonodromy':{'native_owner_observation':'SUPPORTED_DARWIN_RELEASE','production_archive_objects':21,'mathematical_kernel':'CONSERVED_M1','training_required_for_observation':False,'operational_word_selection':False, 'typed_word_observation':True, 'typed_adjacent_destination':True, 'resident_neighborhood_discovery':True, 'bounded_prefix_paging':True, 'geometric_coverage_arms':13, 'curvature_anchor_count':12, 'darwin_release_owner_tests':17, 'antipodal_pairing_qualified':True, 'geodesic_attention_qualified':False, 'intrinsic_anchor_routing_qualified': True, 'intrinsic_anchor_owner_targeted_qualified': True, 'intrinsic_anchor_axes': 6, 'intrinsic_anchor_vertices': 12, 'intrinsic_descriptor_bytes': 6, 'intrinsic_descriptor_unique_vertices': 144002, 'intrinsic_anchor_shortest_step_cases': 1728012, 'intrinsic_anchor_persistent_distance_bytes': 0, 'intrinsic_anchor_full_owner_regression': False,'effectful_operation_admission':False,'full_linux_owner_qualification':'PENDING','public_wire_extension':False},'limits':LIMITS,'claims':CLAIMS,'build':{'source_files':91,'native_translation_units':23,'native_dependency_files':69,'rust_compile_inputs':15,'native_archives':ARCHIVES,'native_archive_hash_scope':'HISTORICAL_REFERENCE','legacy_root_graph':False,'elpis_dso_dependencies':0,'build_entry':'build.sh','source_root':'source','components':groups},'interfaces':{'model':['INSPECT','LOOKUP','READ_ROW','PROPOSE_ADAPT'],'operator':['STATUS','REVIEW','APPROVE','REJECT'],'operator_enrollment_wire':False,'private_rust_api':'DEV_ONLY','production_genesis':'EMPTY','observed_model_disconnect':'CANCEL_PENDING_RETAIN_COMMITTED','observed_operator_disconnect':'CANCEL_PENDING_READ_ONLY_SURVIVAL'},'publication':{'allowlist':sorted(META|set(EXTRA)|{'source/'+p for p in rows}),'unlicensed_crates':[],'public_baseline':'ba7cf4aaca6c52cc1d8f29cc5d4cdbe106f38a63','owner_authorization':True,'first_party_license_authorization':'APACHE_2_0_WITHIN_OWNER_RIGHTS','publication_authorization':True,'provenance_clearance':'OWNER_APPROVED_WITHIN_RIGHTS','source_deletion_authorized':False}}
# Qualified successor source manifest. Historical parent identity remains immutable.
SUCCESSOR_MANIFEST='2c845fa17e005d76d22c369f5e908ad49ed9b2ba67697cf1004aefe3b052e43e'

def validate(root,expected_manifest=SUCCESSOR_MANIFEST,expected_history=HISTORY_SHA):
 assert root.is_dir() and not root.is_symlink(); b=(root/'source.sha256').read_bytes();assert sha(b)==expected_manifest
 rows=manifest(b);assert len(rows)==164 and not REMOVED&set(rows)
 assert files(root)==META|set(EXTRA)|{'source/'+p for p in rows},'package positive allowlist'
 for p,h in rows.items():assert digest(root/'source'/p)==h,p
 for p,h in EXTRA.items():assert digest(root/p)==h,p
 a=(root/'docs/AMENDMENT_4.md').read_bytes(); hist=(root/'docs/ELPIS_MISSION.md').read_bytes(); assert hist.endswith(b'\n\n'+a); hist=hist[:-len(a)-2]
 assert sha(hist)==expected_history and sha(a)==AMENDMENT_SHA and digest(root/'build_standalone.sh')==BUILD_SHA and digest(root/'build.sh')==WRAPPER_SHA,'authority/build bytes'
 d=json.loads((root/'ELPIS_SYSTEM.json').read_text());m=model(rows,sha(hist),sha(a),digest(root/'build_standalone.sh'));m['authority']['source_manifest_sha256']=expected_manifest
 assert d==m,'system authority drift'
 assert (root/'public_export_allowlist.txt').read_text()==''.join(p+'\n' for p in d['publication']['allowlist']),'export allowlist drift'
 for p in ('native/runtime/Cargo.toml','native/ECS_C/session/Cargo.toml'):
  t=tomllib.loads((root/'source'/p).read_text());assert t['package']['license']=='Apache-2.0' and t['package']['publish'] is False
 host=tomllib.loads((root/'source/native/runtime/model_protocol/Cargo.toml').read_text())['package']; assert host['publish'] is False and host['license']=='Apache-2.0'
 assert (root/'README.md').read_text()==readme(d),'README drift'
 return d

def readme(d):
 return '# Elpis native cognitive substrate — public source candidate\n\n'+ '\n'.join('- '+r for r in d['mission']['division'])+'\n\nSee `docs/ELPIS_MISSION.md` (historical text plus Amendment 4) and `ELPIS_SYSTEM.json` (live successor authority). The sealed CR6 compatibility profile retains its own contracts.\n\nThe native C/Rust runtime is a separate bounded, volatile system. No neural model is required to build it. See [offline build and CI](docs/BUILD.md) for a clean source export and a portable Linux build under a 4 GiB/no-swap scope. This is a development build, not a launcher or deployment contract. The production host needs trusted supervisor pipe capabilities; genesis is empty. No production enrollment wire exists.\n\n## Qualification scope\n\n'+ '\n'.join('- '+k+': '+v for k,v in sorted(d['claims'].items()))+'\n\nFirst-party Apache-2.0 licensing authorized within owner rights. Source export is authorized; main promotion requires successful hosted CI. Installation and deployment remain unauthorized. See `docs/PUBLICATION_CANDIDATE.md`.\n'+'\n## Contributors and licensing\n\n- [@abraxis717](https://github.com/abraxis717) ([X](https://x.com/abraxis717)) — Elpis development and HexaFlake computational implementation.\n- [@Akitti](https://x.com/Akitti) — contributor to Elpis through the original HexaFlake concept and geometric architecture.\n\nGeodome derives from [HexaFlake](https://github.com/abraxis717/HexaFlake). See [contributors](CONTRIBUTORS.md), [native licensing and provenance](LICENSES/NATIVE_PROVENANCE.md) and [NOTICE](NOTICE).\n'

_foundation_readme=readme

def readme(d):
 return _foundation_readme(d)+'\n## GPTMonodromy foundation\n\nSee [native foundational operational substrate](docs/GPTMONODROMY_FOUNDATION.md) for implemented capabilities, ownership contracts and successor development.\n'



# GPTMONODROMY_CONTEXT_GOVERNOR_R0
# Qualified Darwin development candidate; Linux CI required.
EXTRA.update({'source/native/GPTMonodromy/run.sh': '74a13d1d43dd1021846594437c600195388c4cda05576c7d84bd5247add89dcf', 'docs/GPTMONODROMY_CONTEXT_GOVERNOR.md': '51c212d40ede7136ea858888c77d4f3717fd427ccfb9b07c892b69149cd53750'})

G0_ADDRESSABILITY.update({
    'payload_lease_qualification': True,
    'qualification': 'DARWIN_FULL_CAPACITY_OWNER_QUALIFIED',
    'hosted_ci': 'REQUIRED',
    'full_directory_metadata_bytes_darwin_x86_64': 320480,
    'combined_metadata_bytes_darwin_x86_64': 1040840,
})

_context_predecessor_model = model

def model(rows,history_sha,amendment_sha,build_sha):
    d = _context_predecessor_model(
        rows,history_sha,amendment_sha,build_sha
    )

    d['gptmonodromy'].update({
        'production_archive_objects': 23,
        'operational_word_selection': True,
        'effectful_operation_admission': True,
        'darwin_release_owner_tests': 59,
        'intrinsic_anchor_full_owner_regression': True,
        'full_linux_owner_qualification': 'PENDING',
        'bounded_context_backing': True,
        'bounded_traversal_continuation_slots': 1,
        'bounded_refinement_session_slots': 1,
        'refinement_attempt_limit': 8,
        'explicit_commit_abort_authority': True,
        'deterministic_untrained_governor': True,
        'native_search_differential_cases': 10571,
        'fuel_callbacks_compared': 5250436,
        'native_owner_measured_invocations': 10210,
        'native_owner_measured_boundaries': 11,
        'native_owner_measured_allocator_calls': 0,
        'native_asan_ubsan_integrated_tests': 59,
        'dense_sparse_canonical_identity': True,
        'latency_acceptance': 'PARTIAL',
        'discovery_p50_ns': 35828,
        'complete_cycle_p50_ns': 49602,
        'complete_cycle_p99_ns': 104216,
        'public_wire_extension': False,
    })

    d['build']['source_files'] = len(rows)

    return d

_context_predecessor_readme = readme

def readme(d):
    return (
        _context_predecessor_readme(d)
        + '\n## Bounded context and deterministic governor\n\n'
        + 'See [context and governor qualification]'
          '(docs/GPTMONODROMY_CONTEXT_GOVERNOR.md). '
        + 'Darwin functional and measured resource arms passed. '
        + 'Successor Linux CI and full latency acceptance remain outstanding.\n'
    )



# FURYAN_NATIVE_R1_SUCCESSOR

_furyan_predecessor_model = model
_furyan_predecessor_readme = readme

def model(rows,history_sha,amendment_sha,build_sha):
    d=_furyan_predecessor_model(
        rows,history_sha,amendment_sha,build_sha
    )

    d['build']['source_files']=len(rows)
    d['build']['native_translation_units']=30

    d['gptmonodromy'].update({
        'production_archive_objects':30,
        'darwin_release_owner_tests':67,
        'native_asan_ubsan_integrated_tests':67,
        'full_linux_owner_qualification':'PENDING'
    })

    d['furyan_locus_oracle']={
        'native_successor':'R1',
        'max_operations':60,
        'ranks':9,
        'max_loci':480,
        'physical_ports':60,
        'proper_rotations':60,
        'generic_owner_advisory':True,
        'single_port_effectful_execution':True,
        'multi_operation_effectful_execution':False,
        'allocation_measured_turns':20512,
        'measured_allocator_operations':0,
        'allocation_instrumented_tests':69,
        'native_sanitizer_tests':67,
        'dynamic_native_stack_records':0,
        'cumulative_stack_high_water':'NOT_MEASURED',
        'abort_lifecycle_p99_ns':36135,
        'commit_lifecycle_p99_ns':43643,
        'persistent_operational_state':False,
        'historical_r0_compatibility':'NOT_ESTABLISHED',
        'linux_ci':'PENDING'
    }

    return d

def readme(d):
    return (
        _furyan_predecessor_readme(d)
        + '\n## FuryanLocusOracle\n\n'
        + 'See [native relational oracle qualification]'
          '(docs/FURYAN_LOCUS_ORACLE.md).\n'
    )

EXTRA = {'.github/workflows/gptmonodromy.yml': '95cb122f4891bdabab5b1d1c44897c53e5bb49c68bde63ef4d48a2b838547ce3', '.github/workflows/native.yml': 'ceaf564bf1bdb6486609ee1f154c320d0cec36d585e4449ab09484c3cb8eaad9', 'CONTRIBUTORS.md': 'bce3894fadae513ee9d12cec4a5abb0901255ac23aa4fedc4b06890ad9dc8f47', 'LICENSE': 'c71d239df91726fc519c6eb72d318ec65820627232b2f796219e87dcf35d0ab4', 'LICENSES/Apache-2.0.txt': 'c71d239df91726fc519c6eb72d318ec65820627232b2f796219e87dcf35d0ab4', 'LICENSES/DS4-MIT.txt': '4a8a1358f5b048627d71e4988de0bafd386f4988991929629e6cb9e29b7b9b2f', 'LICENSES/DeepSeek-V41-MIT.txt': 'f2c6c602815669d292889e5be8c802f2ed950653b77999b1584e8e6aed25d040', 'LICENSES/DeepSeek-recipe-MIT.txt': 'ebb4f09972aee8608be255debaf78451a68e95c290f55c240dec2ecfa16ea6be', 'LICENSES/DeepSeek-tokenizer-MIT.txt': '6e4c38e1172f42fdbff13edf9a7a017679fb82b0fde415a3e8b3c31c6ed4a4e4', 'LICENSES/DeepSpec-MIT.txt': '474817ff0d848f0d44cea7f5ac0b488fe74f599f2a656476a94f215e5e4094c7', 'LICENSES/MULATTICE_MIT.txt': '1126322e2cc8d165adc4c792eeb195717de2bcc7b39be1ce77959d78e87ef685', 'LICENSES/NATIVE_PROVENANCE.md': 'd105baaa48a45dbbe4c140a81762ac43372201e59647a939432733d3fe5aa725', 'LICENSES/PROVENANCE.md': '0306e9c5788fd9c26f2a66bb8e2094400461bcc1963cfbde22ef448b55981c2f', 'LICENSES/cgc/LICENSE': 'c71d239df91726fc519c6eb72d318ec65820627232b2f796219e87dcf35d0ab4', 'LICENSES/hexaflake/LICENSE': 'c71d239df91726fc519c6eb72d318ec65820627232b2f796219e87dcf35d0ab4', 'LICENSES/hexaflake/NOTICE': '7349216806d083f687ccb94fdba9738f20663e2fb5248084fc3e488178235ae3', 'LICENSES/hexaflake/licenses/CPython.txt': '78b12c3a81360b357002334f0e70ea0e92eebf7a9b358805c03c48484945f3bb', 'NOTICE': 'b0ad3905c694a7283e1778b1e61f44c3b70dbf0dbaa614eca5d6805f68a69b95', 'docs/BUILD.md': '05f5c5e89af515c9c28dfc62ff760dabc76c7b9c4649d8251f0c3a64ba72ce7a', 'docs/FURYAN_LOCUS_ORACLE.md': 'a5f0c44870c25c5cf4871ede88540e4f987827c5043067eed7159688fe32783d', 'docs/GPTMONODROMY_CONTEXT_GOVERNOR.md': '51c212d40ede7136ea858888c77d4f3717fd427ccfb9b07c892b69149cd53750', 'docs/GPTMONODROMY_FOUNDATION.md': '307490edcbdefbcb1cf9908b01d7af6e6410c69dbe1cc6fa72e398597a4d7bb9', 'docs/PUBLICATION_CANDIDATE.md': '0031f3eb0eb6032879f8424e337c6432140f8822ea7be414ad3ce37faac88cfb', 'docs/provenance/CR6/NOTICE': '2a38179b5b97b3dc4e74d399b6a2c21bff330fbbff358a7ccf160b7b61da9144', 'docs/provenance/CR6/native/ECS_C/enrollment/PROVENANCE.md': '5889f74709894f697241e18c83f762039de579d75eadde1eff636bdb097d727c', 'docs/provenance/CR6/native/cgc/POOL_PROVENANCE.md': '5e0e0c753acfda140e9f8bb31918887d39e7dccf6dad7796149e86f8c8f0af6e', 'docs/provenance/CR6/native/cgc/PROVENANCE.md': '664f46f7d1017dc5128d4d00b9cad373265e0404bafead708dd459d9f268c6ae', 'docs/provenance/CR6/native/geodome/PROVENANCE.md': 'ec5661df10d5a23f53cffdb33dc4c0430786403050a8033378d2f183cc910c08', 'docs/provenance/CR6/native/geodome/scheduler/PROVENANCE.md': '1d693bdc8edeb02e1c3e40d0fbcc7ffea5d1bf80f562dc77fe00fe798ed7ef27', 'docs/provenance/CR6/native/geodome/state/PROVENANCE.md': '3d95f8559054b2d71be2f740cf89927f7031c10ff4aaf2c3ce028994212b5e3b', 'docs/provenance/CR6/native/runtime/cognitive_binding/PROVENANCE.md': '2865a7c0f50f00e2849cd22496f2b06d6f6b755e610054085cff74f9799ae9c4', 'docs/provenance/CR6/native/runtime/cognitive_transaction/ADAPTATION_PROVENANCE.md': '0820b2e55525b47706342d850a58079ac7661f4e3683a85ffac85487b9e240c4', 'docs/provenance/CR6/native/runtime/cognitive_transaction/COUPLED_PROVENANCE.md': '805cce8f0184dff3946b66ce563b1db02145f991e77b80f692c2236dce3a7564', 'docs/provenance/CR6/native/runtime/cognitive_transaction/PROVENANCE.md': 'ac75725a5a91ac8f2c57750cce401ea344357d1bbb486b94c798c2cc8c1e87b1', 'docs/provenance/CR6/native/runtime/cognitive_transaction/TRANSPORT_PROVENANCE.md': '0a15aad153e248d7c4113b14e702bd4924cf9ed2410071f335d6bd446da2f093', 'source/native/FuryanLocusOracle/README.md': '0ddb19b81983c5fcad95c79753e1943db9e3ea5bbcf2f7130121258b8cac7837', 'source/native/FuryanLocusOracle/reference/FURYAN_R1_CONTRACT.md': 'b4a211212d62fa5afc84fc553b5e0aea4b7e02cea73668f30db3935d1b8297aa', 'source/native/FuryanLocusOracle/tests/geometry.c': '0bf6113ab1e5b1dcde48e639e14283a103b50dddbebcb314868b0ec263b3be0d', 'source/native/FuryanLocusOracle/tests/masked.c': '2f2aa88b51812182a833a35d7b82fa0416879a03d3c3e4ad334b3049d7d7249f', 'source/native/FuryanLocusOracle/tests/resolve.c': '446339c84f3c3e6989f3cb7feb20877c54c29b48304ec4704c7061dea7e95fbb', 'source/native/FuryanLocusOracle/tests/revision.c': 'aa183fe536833bbd73eac91b2c2ebc810c9300853eefbfc36d526b67e98d8f03', 'source/native/FuryanLocusOracle/tests/symmetry.c': 'dd8f9e00055d8fc7920602bb3f4c074a0aa0773e0aa6e99c5a268e1b168f107d', 'source/native/FuryanLocusOracle/tests/verify.c': '43772f37d6e00a965a2b6c67b9ece4c375b06338e14691d13fc8a02784dc66ca', 'source/native/GPTMonodromy/README.md': '76db51310849a43944236c6b13fd86b0a21f1020c7b0455431d68ef84f82bc10', 'source/native/GPTMonodromy/docs/M0_PROFILE.txt': '56817fabd34f5e352bc20533a0824fe910688664749486ce85f6daeda519c04c', 'source/native/GPTMonodromy/docs/M0_RESULTS.md': '713e81718c0e6bef487334862b71e69fa59b4962b8aed410c738060712aa4809', 'source/native/GPTMonodromy/run.sh': '3b54f3bb311017961dded5e09bb074c16bc4996a37e001120ec2d0485fbf9fd0', 'source/native/GPTMonodromy/tests/audit.c': '6690a4078aaf587021085ca9feea6acb5f81ee33ac335f1e2ce5fdc1035b4717', 'source/native/GPTMonodromy/tests/bench.c': '410866ac41e2c62494769c8b2067e2269b37b70e48594094f374c65db43eb8da', 'source/native/GPTMonodromy/tests/check.sh': 'f360f86f188c29acc3a2e67dd44e5d418fdd16d70e2e33b4833a7f7272e84cf6', 'source/native/GPTMonodromy/tests/oracle.py': 'c3462278b18079d94195c9f5df65f06f14aecb7e00d9c1a8d1b92780e9ffd3db', 'source/native/GPTMonodromy/tests/owner.rs': 'e5533d480378624b7f3d3efeb8292e021cf420298261a5736cdeac56c54aefd6', 'source/native/GPTMonodromy/tests/sanitize.sh': '405cd3c69f21b2b9ea3df9d31b5f742df2aa2ea725f694b213eeffbd4fdc0726', 'source/native/GPTMonodromy/tests/verify.c': '283168ec5ec6592cb6c6d4fd2d6167f8b884e07ef81a39b25faeeffab5c3f1bd', 'source/native/Geodome/context/tests/batch.c': 'a05f7c9f05c774684f99154e8c3617d2341bda476dfa59f4d35fa128387a115c', 'source/native/Geodome/context/tests/faults.c': '747747e273c5ecf7a2b8598128595dd65ebb87ec2b20f3b848d4ce2c7c565e75', 'source/native/Geodome/context/tests/generation.c': '74406de40469f68b168d4273b89a8a46227d04a38f536f48b0869ca39b62135a', 'source/native/Geodome/context/tests/geometry.c': 'c71638c4e3071c74f4313c4a4d6ec0c8744db24369e2b75e826156e0d55c49b6', 'source/native/Geodome/context/tests/qualify.c': '296baab03bbc1cd80788ee4d4f708d576ef4bab38e27b889cf6c37039bbec9b4', 'source/native/Geodome/docs/G0_ADDRESSABILITY.md': '7e3f8dffcdc295cd7dd39e43c1beb13068aba04dc6b66fc336923751e7f5d9da', 'source/native/Geodome/sparse/tests/adjacency.c': 'd77941780f3cd351f5ece88be42e906783fc7210ae154ff80b79ea791ed4c96d', 'source/native/Geodome/sparse/tests/edge_rank.c': '7966c05901ef51c1ade9e41f7778c640a0389102a06abcf5d6ab7b123393cd98', 'source/native/Geodome/sparse/tests/embedded.c': 'dbf29ca39694d032fe19394fa10e637274880937e6e4b3f7cbeaa60c04b6c31e', 'source/native/Geodome/sparse/tests/image_generate.c': '48e7a8a5ae63f819cb61b99601b0c8de7abc63c5c42ba88baf30fb233882cdcc', 'source/native/Geodome/sparse/tests/image_standalone.c': 'be113ef1e1e6dbb35edb6d87ac62643caffed24892fc31f8132684497317f8e8', 'source/native/Geodome/sparse/tests/ownership.c': '06e7a7d05cdfe7ef69f22381b02ef2c32056f794983079ef2130c689fc383067', 'source/native/Geodome/sparse/tests/packed.c': 'a0bb95728cea4e1d565d548d81e8dd64f627807d3392be3628cc9a78b07dd65c', 'source/native/Geodome/sparse/tests/procedural.c': '76b5e9133dc80ec5b63d981330e154ea8a85938108536c09753e676e7c5f48ee', 'source/native/Geodome/sparse/tests/unified.c': '3596b184b3a97dc04240505db1591f4b52f220c6e6aa8bbebd059579194f54bf', 'source/native/Geodome/sparse/tools/generate_embedded.py': 'cc5cafadc1fe6afb7a099b0e5a747d2c30552ed56915b76908e9a78228ccfa14', 'source/native/H_ECS/README.md': 'c725b5a95b7e037ce94aaf641ddbea07b745b00f734e6c6a3cb4f2f8fd49f090', 'source/native/H_ECS/build.sh': 'dba520e9d63dd4771187f4f748f19d21770cd8da2cf8ad81cd3825f538d500ac', 'source/native/H_ECS/docs/ARCHITECTURE.md': 'd61870e34415d4cc708e5fd97bbe03b72fba4932260638be80cb50e7aa7696fc', 'source/native/H_ECS/docs/QUALIFICATION.md': '65cf9eb3f7b44678732ed6cca834aacb29958a5f916a03a83a24855e8edb7def', 'source/native/H_ECS/docs/QUALIFICATION_SCOPE.md': '46584f88a5c3d545cc1eea8b92abe652fde4ede03d5679a9d5a41d592de44fe2', 'source/native/H_ECS/docs/R0_QUALIFICATION.md': 'c29277220d06aa09a929b93d01e7b35f5b9b771a0a5448fa95dccbdb3b81da29', 'source/native/H_ECS/docs/SOURCE_MANIFEST.sha256': '10c8920919304e71df2d2df683f8d418249741017aaf500ef4607c002344c0d7', 'source/native/H_ECS/docs/TEMPORAL_FACULTIES.md': '4203c85ffcb3b9540c99c770dd48c976a3dbc6aa4bbfa68766ae4b477cabac4e', 'source/native/H_ECS/include/elpis/hecs.h': 'acf406c5ce612c9d792afdcc8f0710cfbac9d6b632dc2c60ecc9f2012192264f', 'source/native/H_ECS/include/elpis/hecs_admission.h': '1f062d0499bb6af0940a69cbd09b4e35aa19c04c73c6c799a88e8e2b5f635901', 'source/native/H_ECS/include/elpis/hecs_bound.h': '195d7d2bf7b297cbf99a92f58bd9e09c1bb8a658806cdbad16f6efa9452dbc01', 'source/native/H_ECS/include/elpis/hecs_compact.h': 'e494f5039de4108d2dd104d4d3a27179011e899aa2fa38d022bfcd765943fa2e', 'source/native/H_ECS/include/elpis/hecs_control.h': 'ba0d0a949fde3a1ddef8e88036f3dfd5a6f8204da94453c4a6c6833b2eec17ca', 'source/native/H_ECS/include/elpis/hecs_funnel.h': '3625800f13997a45465bc46da4eb307adc8b94e6781ffc82024a4422ee3f28a7', 'source/native/H_ECS/include/elpis/hecs_identify.h': '654bcc46f5e5d29a2dfa532087be29c122567942cf3367efe4be42b1d647fc97', 'source/native/H_ECS/include/elpis/hecs_prospect.h': '603c02c56f2ac904eec794cc81cf6701acf3db3237aaefba1a475eed14a5d530', 'source/native/H_ECS/include/elpis/hecs_publish.h': 'ee648e475d6b945c7192a22a11f242671ab13b62ed2cdfef10ee25e3d251bf29', 'source/native/H_ECS/include/elpis/hecs_temporal.h': 'a2143392f8260b0d864c80500b53d88e92fc88b2449c0693f5e200849dfd3284', 'source/native/H_ECS/include/elpis/hecs_typed_admission.h': '0ca770099621e23ecbe57aa90de0fd93b4df4e16121d938754b213ec0534f85e', 'source/native/H_ECS/src/hecs.c': '6b67d6f104c229eb6ae4d5ad6f0b9b37d147a635108c4b5de435a647960a5e39', 'source/native/H_ECS/src/hecs_admission.c': '20c2fdf371fac59bcf58504dc2dc0046a02d39ea04225ac103e41bbd140e870d', 'source/native/H_ECS/src/hecs_bound.c': 'd305475a16e525b5e71be59064df2a8b281815f41edc63edeb90921d4eca57de', 'source/native/H_ECS/src/hecs_control.c': '017fdea283d82f518426ac83c9498ab9b48bdd46d8350f4f43f93b35b3ff3fe6', 'source/native/H_ECS/src/hecs_funnel.c': '5158d0b00a33b8db28e49db9ad150f46c59ced9c171cdee022f226184264bdfb', 'source/native/H_ECS/src/hecs_identify.c': 'a116935983c28b5eb43e4a7254e0fbb83c50ab548e0352849e1417efc5cbe094', 'source/native/H_ECS/src/hecs_prospect.c': 'bf9189d9976a9260b837c45eed05f33f6a3204911e752379c2256e23f02ba024', 'source/native/H_ECS/src/hecs_publish.c': '398b75c95a116154c548bc2d83375c5906c76df097f12f6d5116a09bc575dff2', 'source/native/H_ECS/src/hecs_temporal.c': '527568d3f1d7589a9bfd21a300302ece28b3e51a69425c118077e3fb9baeac4a', 'source/native/H_ECS/src/hecs_typed_admission.c': '3855cb1fa7f7c71dbb8ba49fe264b8b36e4f4c012fc1f6b0713164ea51d11568', 'source/native/H_ECS/tests/admission_qual.c': '3acd479479105690095c7e5045251ffb50a8f1b6a237fbc9e3c92bd7efdfaf6f', 'source/native/H_ECS/tests/bound_qual.c': 'e0c6c9947f65cdfb10419ea2d5586a1871bd13959a95093a4b1f1c6e6fcef77b', 'source/native/H_ECS/tests/composition_qual.c': '9ddbab3141b716ca3e31676cfe26b051682e2d8ff1236adc21bdea1c98a1acdc', 'source/native/H_ECS/tests/controlled_reference.c': '3797a185589dc92dafa2d702cd5baafb0d5f32fec2f9a7fa707ca9ddb9846a34', 'source/native/H_ECS/tests/funnel_qual.c': '0506dc5aae57f27ac65b41c17d11d3758040a7c14784cd0491b8b6f1c750f49c', 'source/native/H_ECS/tests/planner_qual.c': 'ee2be8acceb4d57847341829bbf53f0ccf325f7b77aefd937b704ce95bef9536', 'source/native/H_ECS/tests/prospect_qual.c': '83e42e64f8e6400386581cc3bf14dbde3647c3bfdb8980505c66ca3ba8418765', 'source/native/H_ECS/tests/temporal_qual.c': 'd6ed6d33d0db959ef97a73da1804eb8219f6c33c3d36cf364a66783a4db7c5bc', 'source/native/H_ECS/tests/typed_admission_qual.c': '81d5ff22c7705143debfa0c18951440790f28bf0408c1cf9e2e7a3500b0fe463', 'source/native/nanoGPT/README.md': 'a4cfd100c403dccb0a325634fdd36f724d64618a067f125bd45e3e0d180f2061', 'source/native/nanoGPT/build.sh': 'ddc1379d2ecc7be98b90d8480b0de8d10a870b3d4ebd28be777c0a04d83767c6', 'source/native/nanoGPT/include/elpis/nanogpt.h': 'eb6d07468045142ad6d01479880f7dd1f5a36e2f6e04072555436eef35726b4e', 'source/native/nanoGPT/include/elpis/nanogpt_native.h': '507ec764adaf7433d4774f221de7b3766fb1afb45796b45750c38bab812a1738', 'source/native/nanoGPT/src/nanogpt.c': '21e070870244bb15a53668241a2b2b5c1f115c1dfa9dc4128d4b717a290c68a7', 'source/native/nanoGPT/src/nanogpt_native.c': '6736e67a38ffa1e133a606faa610f5d74a6b027aecdc08d0608fc03da4dc5c2a', 'source/native/nanoGPT/tests/nanogpt_qual.c': '8b486b3962347905939a3d55e33252b6c643cdd7528e0a37cbfdb652abc3ebe4'}


# Native HARP and recurrent addressing successor.
_geodesic_addressing_predecessor_model = model
_geodesic_addressing_predecessor_readme = readme

def model(rows,history_sha,amendment_sha,build_sha):
    d = _geodesic_addressing_predecessor_model(
        rows,history_sha,amendment_sha,build_sha
    )

    d['build']['source_files'] = len(rows)
    d['build']['native_translation_units'] = 39

    d['native_geodesic_addressing'] = {
        'release': 'R4P1',
        'manifest_source_files': 164,
        'repository_source_files': 244,
        'production_archive_objects': 39,
        'darwin_release_owner_tests': 77,
        'native_harp_context_capacity_bytes': 10000000,
        'harp_logical_page_tokens': 32,
        'harp_encoded_page_bytes': 36,
        'harp_physical_page_bytes': 1024,
        'harp_aligned_token_capacity': 8749984,
        'authenticated_rolling_ingress': True,
        'authenticated_candidate_consumption': True,
        'pinned_prefix_sealing': True,
        'metered_retirement': True,
        'recurrent_workspaces': 12,
        'recurrent_cells_per_workspace': 60,
        'recurrent_values_per_cell': 16,
        'recurrent_binding_loci': 720,
        'bilateral_associations': 30,
        'triangular_associations': 20,
        'maximum_predictive_candidates': 32,
        'recurrent_plane_bytes': 76048,
        'immutable_association_incidence_bytes': 220,
        'darwin_native_owner_bytes': 93984,
        'darwin_owner_padding_delta_bytes': 0,
        'exact_residency_admission': True,
        'standalone_recurrent_qualification': 'PASS',
        'recurrent_storage': 'EMBEDDED_INACTIVE',
        'live_recurrent_execution': False,
        'authenticated_recurrent_observation': False,
        'metered_recurrent_prediction': False,
        'predictive_utility_qualification': 'PENDING',
        'integrated_recurrent_sanitizer_qualification': 'PENDING',
        'native_toolbox': 'DEFERRED',
        'linux_ci': 'PENDING'
    }

    return d

def readme(d):
    previous = _geodesic_addressing_predecessor_readme(d)
    return previous.rstrip() + """

## Native HARP and recurrent geodesic addressing

This successor establishes authenticated, bounded native HARP
context storage and independently qualified recurrent numerical
and associative primitives.

The physical context capacity is 10,000,000 bytes. Aligned
packed storage supports up to 8,749,984 complete-page tokens,
subject to the configured rolling and pinned-prefix policy.

The recurrent plane contains twelve numerical workspaces,
720 address-binding loci, thirty bilateral associations and
twenty triangular associations. Predictive candidate construction
is bounded to thirty-two candidates.

RuntimeCore embeds 76,048 bytes of inactive recurrent state.
The owner retains context, resource, transaction and publication
authority. No live recurrent observation or predictive execution
is authorized by this release.

The Darwin release regression passed 77 owner tests, including
exact residency admission and refusal recovery. The production
archive contains 39 native translation units.

Historical qualification metrics describe their original
development tranches. Standalone recurrent qualification does
not constitute qualification of live integrated execution.

Remaining work includes recurrent lifecycle coupling,
authenticated observation, metered predictive consumption,
H_ECS/nanoGPT binding, predictive utility qualification,
integrated resource qualification and the Native Toolbox.
"""



# Native Toolbox: optional developer-side tooling.
# No Lean dependency or regression execution in CI.
# Production manifest and runtime build unchanged.

TOOLBOX_EXTRA = {'source/native/toolbox/AdmissionClosureProofAudit.lean': '027054fb9a894955090994ad89cb65ed5df087c5b02fa7ee7ad7d364c701d136', 'source/native/toolbox/AggregateMain.lean': 'c690a4a7e8fbc7cb38a0697ce1c132b2264593aa9bd0aa25b80c047b2778d6ac', 'source/native/toolbox/AggregateProofAudit.lean': '0b61f8d40b62ae374dd2f0759c305c8b271ce39866cceebd459a1dbfb9a66ee0', 'source/native/toolbox/EndpointClosureProofAudit.lean': '8213c5dac1effadf21ca9fdda2757966d209ebc0b55e35f0be57b9e2a9bbac67', 'source/native/toolbox/Main.lean': '9c67696ef217fa13efb80a8d2376711b24742f69f18e2470a639175a78e85eed', 'source/native/toolbox/PhysicalMain.lean': 'ba0bbc6d7673d67e8488ecd5a347cf2a93f0a4f6011fce6231616e4153f09bc2', 'source/native/toolbox/PhysicalProofAudit.lean': '88b4c5295002ee697a74d6dda3214cf33bb029cd81c0b30eb4258149fe81ee87', 'source/native/toolbox/ProofAudit.lean': '381649ca97da093d6f2933c632b9b842f5bfecfb98c95464ec0df755e12e95f2', 'source/native/toolbox/QueryInvariantsProofAudit.lean': '78e2a8f24d0af3ed34675504acf9f49d52708a35e192eb2c27c65547aed968f9', 'source/native/toolbox/README.md': '4a3c4fa85a485660e4874b9baee899fa436d811ac918dd25de5883d07251f8b6', 'source/native/toolbox/ReconcileMain.lean': '958c2b56e5ceb0a61e8c6472da0f99edb5738f45082899914690fe7e3d4ff1cb', 'source/native/toolbox/ReconcileProofAudit.lean': '297ee454b6547919d9157da2c000a52e7fe18bf911f1aa46f6896879536f40e1', 'source/native/toolbox/RelationalMain.lean': '6abdf922eb4f2be509586fc8a4233306812f8c71262b153973afc6077934db89', 'source/native/toolbox/RelationalProofAudit.lean': '6f55e0e758a34d502c536be63e2b6f13faaf12c8e5cf01c4dda28ef53c03e1be', 'source/native/toolbox/Toolbox.lean': 'e23d2509dc7d78c7e974a709bd82f3d969dc8a6ca0b0398e7770a8d545c988ea', 'source/native/toolbox/Toolbox/Address.lean': '4f22143792fdff4e5972d4f104a988d9845873ebbe7d13818599b26f825d610a', 'source/native/toolbox/Toolbox/AdmissionClosure.lean': '0162f5659676de9069054745eb7ff5d8295cf4b749af733d214a8488d623dc94', 'source/native/toolbox/Toolbox/Aggregate.lean': '4e62dcd4d6c21c52ebb6280c1a07514a27a2dfa9f7f95542547501de958f2a04', 'source/native/toolbox/Toolbox/AggregateImport.lean': '76ed4e5da04b19b600c0c430f1cfe6bd7aac4a907f93b4fd6253957fb314b520', 'source/native/toolbox/Toolbox/Catalogue.lean': '3c46d26fd367cc71d4c045c1ed51bc50c12f7d1053a13049633e897cdb7609e7', 'source/native/toolbox/Toolbox/Diagnostic.lean': '0475c68c91973cfa1f43d9372920a74a97423d3a72550bd5e6a899d5d256b58b', 'source/native/toolbox/Toolbox/EndpointClosure.lean': '1a074024759dc097f667114825886d5b9ff704e2be0de36470b7f33a1b69171b', 'source/native/toolbox/Toolbox/Entity.lean': 'df8059037964f7c52c4e282f121517aba5d6354ed8ab777ea1dc0c5eb887a40b', 'source/native/toolbox/Toolbox/EvidenceAdmission.lean': '7458826230ae6bf432eecea299b35b5b10e38b6efdf0e5201dfd0573870cbfd0', 'source/native/toolbox/Toolbox/Import.lean': '20914ab5913339f972dcd714d6d668050a29197c23063035cd849b501284d382', 'source/native/toolbox/Toolbox/Physical.lean': 'bccfb75a093425353a5c14144e5426525d66615a9d92881f12d309fe0651dd72', 'source/native/toolbox/Toolbox/PhysicalQualification.lean': '556e0e7db7a15900e5b031512420071db3d94441f49a11ee0b8f7bfe766a2d5e', 'source/native/toolbox/Toolbox/Qualification.lean': 'a0a2da72136f520fcc2f13ec01b5bd119adb7f31c10b0aad19c953123fe55d87', 'source/native/toolbox/Toolbox/QueryInvariants.lean': '54b53e3286babae9a30620c0563f8441df3fea8c67c1dd668531feef4e8ced44', 'source/native/toolbox/Toolbox/Reconcile.lean': '926c386b0d4ad3eec216354c282f880640d1b24ff12e9d79dc4e8182f5ad77c2', 'source/native/toolbox/Toolbox/Relational.lean': 'ed87cf80ace830d3187146a14d8fec437abd613cec23d55a875816848dfc36ac', 'source/native/toolbox/Toolbox/RelationalImport.lean': '1d113a78fa5be846eeeeddf207effdc988997b144d54e0421037fef1ed91e93e', 'source/native/toolbox/Toolbox/RelationalInvariants.lean': 'ad26c714e5b1f183417cf21c8ab35173b0016f288c63715fae47a94e8f218a23', 'source/native/toolbox/Toolbox/Resolve.lean': '885cea42422b763b84d59fdb334d22d04c9ad3a3281012de4649494a99b2197d', 'source/native/toolbox/Toolbox/Traversal.lean': 'ec53e3b784cd97d444200e006ec3bd0b7168edcd4f6b04982beb079fb5fc46b2', 'source/native/toolbox/Toolbox/TraversalCapacity.lean': '03dd8b18930f5560731fe6058e316bdbe191316e4a8026f80bf9cb6579ab1928', 'source/native/toolbox/Toolbox/TraversalEquality.lean': '95924766f6e1ee3f21d11584376c168682ac3e44dfc9e5cd859c3b64f91f78e5', 'source/native/toolbox/Toolbox/TraversalMembership.lean': '495e203500308cf6e85070fb2fc581ca503b45d27750e936fd52c6d9cda913e6', 'source/native/toolbox/Toolbox/WalkInvariants.lean': 'f326119d31c27e97b209bda883723a1c3361c01d46549d566e60f46823b5a40e', 'source/native/toolbox/TraversalCapacityProofAudit.lean': '5eba13746d4b6d03e8f294ec2e3c5ec5d23d72e1647789ddd14144eedba82da9', 'source/native/toolbox/TraversalMain.lean': '04ba84b9f28f59dcd335ed1a0cc6b23796788806f7ec193edaa62dd880d90cd6', 'source/native/toolbox/TraversalMembershipProofAudit.lean': '471bbcd22bfcb422b1ed3e3fe0db2222d705ac5c2b0883eda14f272ea2060ba8', 'source/native/toolbox/TraversalProofAudit.lean': 'ab21a49c163d9be9a74849708425f33c4b721422169db6e9f32916af2e9a857e', 'source/native/toolbox/WalkInvariantsProofAudit.lean': 'c1a48c2c321ac58c4a0db19aeadadc3c5796eae25f80519bb81a0d8cece8e459', 'source/native/toolbox/fixtures/identities.tsv': 'c5d4cd61a0795d15408bcd59e50fb0bb7a7ee985da89907bdbbdb180288eddcd', 'source/native/toolbox/fixtures/instances.tsv': '2ac1b4eee161d81bda967bc6d17d6b33fde693375681ee8a8d856b77dd9f984b', 'source/native/toolbox/fixtures/ownership.tsv': '8d137ca473438a4d5693c556eee5777963e7d9a70a582123e6f290ecb6b82cf0', 'source/native/toolbox/fixtures/projection_manifest.json': '55d8855677f1a0de3f23c28b8310a58239d48b25996ad307ee8c4d39fb0cb8d9', 'source/native/toolbox/fixtures/relation_evidence.json': '056a8ce72e01f65ad9a29fc7402a653aad26052c30b48347d114ac29cef0856d', 'source/native/toolbox/fixtures/relations.tsv': '2ee8dbddf676016da50ceedfb0f2e9416e2ade984b89c0d29a88ebafd65ebab6', 'source/native/toolbox/fixtures/units.tsv': '42d0142ab9b8d6b4cf178d9994ca75512cd80108dd53496c3ec9db4d69b3b695', 'source/native/toolbox/lakefile.toml': 'a52cca2693e53d1cbe3db1190343eca641472a762ee197d55d95b032f9662e7c', 'source/native/toolbox/lean-toolchain': '55e97be96000b5e9e290c9e74482e5e317861499a5540353ce845471bded8cea'}

assert not set(TOOLBOX_EXTRA) & set(EXTRA)
EXTRA.update(TOOLBOX_EXTRA)

_toolbox_predecessor_model = model

def model(*args, **kwargs):
    result = _toolbox_predecessor_model(*args, **kwargs)

    def update_scope(node):
        if isinstance(node, dict):
            if 'native_toolbox' in node:
                assert node['native_toolbox'] == 'DEFERRED'
                node['native_toolbox'] = 'DEVELOPMENT_CATALOGUE_VALIDATOR'
            if 'repository_source_files' in node:
                assert node['repository_source_files'] == 244
                node['repository_source_files'] = 297
            for value in node.values():
                update_scope(value)
        elif isinstance(node, list):
            for value in node:
                update_scope(value)

    update_scope(result)
    result['publication']['allowlist'] = sorted(
        set(result['publication']['allowlist'])
        | set(TOOLBOX_EXTRA)
    )
    return result



# R5 native HARP/recurrent owner integration.
# Historical qualification records remain unchanged.

_r5_predecessor_model = model
_r5_predecessor_readme = readme

def model(*args, **kwargs):
    d = _r5_predecessor_model(*args, **kwargs)
    d['geodome_addressability']['harp_integration'] = True
    d['native_geodesic_addressing'].update({
        'release': 'R5',
        'darwin_release_owner_tests': 82,
        'recurrent_storage': 'EMBEDDED_LIFECYCLE_COUPLED',
        'live_recurrent_execution': True,
        'authenticated_recurrent_observation': True,
        'metered_recurrent_prediction': True,
        'multi_anchor_observation': True,
        'prediction_context_consumption': True,
        'prediction_physical_reads': 0,
        'live_proper_rotation_trajectories': 60,
        'internal_binary32_comparisons': 6600,
        'direct_candidate_boundary_cases': 27528,
        'direct_candidate_overflow_cases': 136,
        'direct_candidate_boundary_qualification': 'PASS',
        'live_owner_overflow_qualification': 'PENDING',
        'predictive_governor_integration': 'PENDING',
        'predictive_utility_qualification': 'PENDING',
        'integrated_recurrent_sanitizer_qualification':
            'PASS_NATIVE_ASAN_UBSAN_RUST_OWNER_82_OF_82',
        'workspace_tooling_publication': 'DEFERRED',
        'linux_ci': 'PENDING',
    })
    return d

def readme(d):
    return _r5_predecessor_readme(d).rstrip() + """

## R5 native HARP and recurrent owner integration

The preceding R4P1 section describes the historical inactive
recurrent-plane release. R5 supersedes that execution status.

RuntimeCore now couples the embedded recurrent plane to the
HARP lifecycle, supports authenticated single- and multi-anchor
observation, and exposes metered read-only associative prediction.

Prediction constructs at most 32 resident logical candidates.
Physical context materialization remains a separate metered
operation. The recurrent plane remains 76,048 bytes, with twelve
workspaces, thirty bilateral and twenty triangular associations.

Darwin qualification includes the complete 82-test owner suite,
60 live proper-rotation trajectories, 6,600 exact internal
binary32 comparisons and 27,528 direct candidate-boundary cases.

The direct candidate overflow boundary is qualified. Live-owner
overflow, predictive H_ECS/nanoGPT integration and matched
predictive utility remain outstanding.

Final integrated native ASan/UBSan qualification passed all 82
Rust owner tests with zero reported findings. Rust itself was not
instrumented and leak detection was disabled. Hosted Linux
qualification remains required. The Native Toolbox remains optional developer
tooling. Workspace tooling publication is deferred.

No autonomous persistent operational mutation or unbounded
runtime growth is introduced by this release.
"""


if __name__=='__main__':
 validate(pathlib.Path(sys.argv[1]));print('SUCCESSOR_BOUNDARY=PASS')
