#!/usr/bin/env bash
set -Eeuo pipefail
trap 'rc=$?; echo "HOLD_PROD_BUILD_LINE=$LINENO RC=$rc COMMAND=$BASH_COMMAND" >&2' ERR
SRC=$1; OUT=$2; N=$SRC/native; R=$N/runtime; G=$N/Geodome; C=$N/CGC; E=$N/ECS_C/enrollment; S=$N/ECS_C/session; H=$N/substrate; K=$N/ECS_G; B=$R/cognitive_binding; D=$R/cognitive_transaction
mkdir -p "$OUT"
incs=("$N/nanoGPT/include/elpis" "$N/H_ECS/include/elpis" "$G/scheduler/include" "$G/context/include" "$G/include" "$G/state/include" "$H/include" "$C/include" "$E/include" "$S/include" "$K/include" "$B/include" "$D/include" "$G/state/src" "$G/scheduler/src" "$C/src" "$E/src" "$D/src" "$R")
flags=(-std=c11 -O2 -Wall -Wextra -Wpedantic -Werror -fPIC -fvisibility=hidden -ffp-contract=off -fno-fast-math -fno-builtin-malloc -fno-builtin-calloc)
flags+=("-I$G/sparse/include" -DGDP_STANDALONE "-I$N/GPTMonodromy/include" "-I$N/GPTMonodromy/integration")
for i in "${incs[@]}"; do flags+=("-I$i");done
for f in check_evidence create destroy entity_at entity_find next_entity_id read_coordinate transition; do flags+=("-Delpis_ecs_c_session_${f}=cr5_session_${f}");done
units=("$N/nanoGPT/src/nanogpt.c" "$N/nanoGPT/src/nanogpt_native.c" "$N/H_ECS/src/hecs_typed_admission.c" "$G/sparse/src/geodome_packed.c" "$G/sparse/src/geodome_procedural.c" "$G/sparse/src/geodome_edge_rank.c" "$G/sparse/src/geodome_sparse.c" "$G/sparse/src/geodome_embedded.c" "$G/src/geodome_address.c" "$G/context/src/geodome_context.c" "$G/context/src/geodome_context_geometry.c" "$C/src/cgc_r97w.c" "$K/src/ecsg_math.c" "$H/src/sha256.c" "$B/src/cognitive_binding.c" "$D/src/evidence_image.c" "$D/src/state_image.c" "$D/src/pool_image.c" "$R/cr5_borrowed_coordinator.c" "$R/reusable_scheduler.c" "$R/production_capabilities.c" "$N/GPTMonodromy/src/m0.c" "$N/nanoGPT/src/gptmonodromy_address.c")
flags+=("-I$N/FuryanLocusOracle/include")
units+=("$N/GPTMonodromy/src/gm_ports.c" "$N/GPTMonodromy/src/gm_a5.c" "$N/FuryanLocusOracle/src/furyan_locus.c" "$N/FuryanLocusOracle/src/furyan_resolve.c" "$N/FuryanLocusOracle/src/furyan_geometry.c" "$N/FuryanLocusOracle/src/furyan_symmetry.c" "$N/FuryanLocusOracle/src/furyan_revision.c")
flags+=(-I"$N/runtime/recurrent" -I"$N/runtime/harp")
units+=("$N/runtime/recurrent/association.c" "$N/runtime/recurrent/ersa_lazy_specialized.c" "$N/runtime/recurrent/recurrent_binding.c" "$N/runtime/recurrent/recurrent_binding_action.c" "$N/runtime/recurrent/recurrent_candidates.c" "$N/runtime/recurrent/recurrent_observation.c" "$N/runtime/recurrent/recurrent_observation_conditioned.c" "$N/runtime/recurrent/recurrent_observation_sparse.c" "$N/runtime/recurrent/recurrent_orchestration.c")
objects=(); for u in "${units[@]}"; do o="$OUT/$(basename "${u%.c}").o"; "${CC:-gcc}" "${flags[@]}" -c "$u" -o "$o"; objects+=("$o");done
rm -f "$OUT/libcr5_production.a"; ar rcs "$OUT/libcr5_production.a" "${objects[@]}"
python3 -I -B - "$OUT/libcr5_production.a" <<'PY'
import subprocess,sys,collections
p=sys.argv[1]; text=subprocess.check_output(['nm','-g',p],text=True)

def normalize_symbols(rows):
    # Detect the C ABI symbol convention from the archive,
    # not from the operating system running the validator.
    names={r[-1] for r in rows}

    plain='ct_create_borrowed' in names
    prefixed='_ct_create_borrowed' in names

    assert plain != prefixed, 'ambiguous C symbol ABI'

    normalized=[]

    for row in rows:
        row=list(row)

        if prefixed and row[-1].startswith('_'):
            row[-1]=row[-1][1:]

        normalized.append(row)

    return normalized

def object_members(members):
    # Exact archive metadata names only.
    # Unknown entries remain subject to validation.
    metadata={
        '/',
        '//',
        '/SYM64/',
        '__.SYMDEF',
        '__.SYMDEF SORTED',
        '__.SYMDEF_64',
        '__.SYMDEF_64 SORTED',
    }

    return [
        name for name in members
        if name not in metadata
    ]

def validate_members(members):
    objects=object_members(members)

    assert len(objects)==39, objects
    assert len(set(objects))==39, 'duplicate archive member'
    expected_objects={
        'nanogpt.o',
        'nanogpt_native.o',
        'hecs_typed_admission.o',
        'geodome_packed.o',
        'geodome_procedural.o',
        'geodome_edge_rank.o',
        'geodome_sparse.o',
        'geodome_embedded.o',
        'geodome_address.o',
        'geodome_context.o',
        'geodome_context_geometry.o',
        'cgc_r97w.o',
        'ecsg_math.o',
        'sha256.o',
        'cognitive_binding.o',
        'evidence_image.o',
        'state_image.o',
        'pool_image.o',
        'cr5_borrowed_coordinator.o',
        'association.o',
        'ersa_lazy_specialized.o',
        'recurrent_binding.o',
        'recurrent_binding_action.o',
        'recurrent_candidates.o',
        'recurrent_observation.o',
        'recurrent_observation_conditioned.o',
        'recurrent_observation_sparse.o',
        'recurrent_orchestration.o',
        'reusable_scheduler.o',
        'production_capabilities.o',
        'm0.o',
        'gptmonodromy_address.o',
        'gm_ports.o',
        'gm_a5.o',
        'furyan_locus.o',
        'furyan_resolve.o',
        'furyan_geometry.o',
        'furyan_symmetry.o',
        'furyan_revision.o',
    }
    assert set(objects)==expected_objects, objects

    return objects

rows=[l.split() for l in text.splitlines() if l.strip() and not l.endswith(':')]
rows=normalize_symbols(rows)
assert not any('elpis_ecs_c_session_' in l for l in text.splitlines()),'unmapped session reference'
refs={r[-1] for r in rows if r[-2]=='U' and r[-1].startswith('cr5_session_')}
expected={'cr5_session_'+n for n in ('check_evidence','entity_at','entity_find','next_entity_id','read_coordinate','create','destroy','transition')}
assert refs==expected,refs
owners=collections.Counter(r[-1] for r in rows if r[-2] in ('T','D','B','R'))
assert all(owners[n]==1 for n in expected|{'ngpt_infer','ngpt_governor_propose','ngpt_native_encode','ngpt_native_propose','ct_governor_observe','ct_governor_admit_mode','hecs_native_observe','hecs_native_admit','ct_create_borrowed','ct_commit','eve_commit','gds_create','cgp_create','gsc_create','gsc_workspace_reserve','ct_budget_start','ct_budget_end','ct_budget_open','ct_budget_usage','m0_owner_read','ngpt_address_read','m0_resolve','m0_then','m0_inverse','m0_apply','m0_label'})
assert all(owners[n]==1 for n in {
    'gdc_create','gdc_destroy','gdc_inspect','gdc_metadata_plan',
    'gdc_publish','gdc_remove','gdc_apply',
    'gdc_resolve','gdc_resolve_mapping',
    'gdc_validate_mapping','gdc_geometry_resolve',
    'ct_context_inspect','ct_context_resolve_mapping','ct_context_validate_mapping'
}), 'directory capability ownership'
assert all(owners[n]==1 for n in {
    'ct_furyan_prepare',
    'ct_furyan_resolve',
    'ct_furyan_resolve_single',
    'ct_furyan_resolve_arc',
    'fl_resolve_masked',
    'fl_revision_resolve',
    'ct_furyan_prepare_single',
    'ct_furyan_validate',
    'ct_furyan_begin_single_arc',
    'fl_verify',
    'fl_resolve',
    'fl_revision_prepare',
    'fl_revision_validate',
    'gm_a5_build',
    'gm_port_resolve'
}), 'Furyan production ownership'
assert not any('probe' in n or n.startswith('cr5_retained_') or n.startswith('elpis_qual_') for n in owners)
assert all(owners[n]==1 for n in {
    'rl_activate','rl_sync','rl_retire',
    'cr_observe','rp_predict'
}), 'recurrent production ownership'
members=subprocess.check_output(['ar','t',p],text=True).splitlines()
objects=validate_members(members)
print('PROD_ARCHIVE_METADATA_ENTRIES='+str(len(members)-len(objects)))
print('PROD_NATIVE_TRANSLATION_UNITS=39\nPROD_CAPABILITY_SYMBOL_OWNERSHIP=PASS\nPROD_TEST_PROBE_SYMBOLS=0\nPROD_STRICT_ARCHIVE=PASS')
PY
