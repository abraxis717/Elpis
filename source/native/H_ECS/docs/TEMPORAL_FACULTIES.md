# Native temporal faculties

## Ownership

H_ECS is a standalone native C99 computational component.
It has no scheduling, mutation or action-execution authority.

The caller owns observations, histories, revision lineage,
forecast caches, candidate actions, objectives and admission
of recommendations into external systems.

Calls require caller serialization.

## Temporal estimator

The temporal estimator uses a 512-sample history, centered
AR2 fitting, a bounded sixteen-step point forecast, lazy
catch-up of at most 32 ticks and periodic reconstruction.

The qualified reconstruction interval is 1024 ticks.

The estimator is request-driven. It does not poll, maintain
its own observation history or allocate heap memory.

Measured persistent estimator state: 120 bytes.

## Admission

S3 uses paired matured prediction errors, EMA memory 64,
a 5 percent entry advantage, zero exit advantage and a
32-observation warmup.

The baseline error observer uses fast and slow memories
of 8 and 64 observations.

Scheduled probes use a 64-tick window every 256 ticks.
Event probes use a ratio threshold of 2, four consecutive
qualifying observations and a 64-tick cooldown.

S3 recommends selection. It does not execute forecasts.

Measured admission state: 328 bytes.

## Composition

At observation tick t, the admission mechanism evaluates
a prediction targeting t+6.

For a forecast published at tick r, the zero-based cache
index is t-r+5. Cache age must be below eight ticks.

A cache must match the current revision. Failed refreshes
invalidate the cache and cause baseline fallback.

Measured caller cache: 160 bytes.
Combined temporal state excluding history: 608 bytes.

## Qualification

R0G8B1A:
- 2,316,202 mechanical checks.
- 66,144 accepted forecasts.
- Maximum reconstruction error 3.46057555132e-12.

R0G8B1B:
- 29,360,793 mechanical checks.
- 2,097,152 synthetic observation ticks.
- 512 event wakes.
- 6,560 refresh refusals.

R0G8B2:
- 34,286,861 mechanical checks.
- 2,094,336 scored predictions.
- 503 injected refresh failures.
- 256 revision changes.
- 7.425649095 percent aggregate refresh saving.
- Positive selective forecast utility against persistence
  in eight synthetic regimes.

These are mechanical and synthetic utility results.
They do not establish production utility.

Persistence is a weak baseline for independent noise.
Unconditional forecasting outperformed selective
forecasting in every measured regime.

S3 is optional. Its wall-clock advantage has not been
established.

Historical full TBCC replay, actual TBCC integration,
large-offset conditioning and legacy hardware execution
remain unqualified.

No mandatory Blood, GPU, Rust, AVX2 or TBCC dependency.
