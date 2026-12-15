# 0.7.0-alpha7 — Multi-node Traffic Optimization

## Scope
This increment reduces persistent timing alignment without requiring a shared time source. It changes local scheduling only: no wire format, NVS schema, radio policy or automatic frequency/PHY/power changes. It is not TDMA, collision detection, CSMA or a reservation protocol.

## Associated node scheduling
For ordinary periodic scheduling, the configured interval remains nominal. The next interval includes a deterministic pseudorandom offset in the range [0, min(period/20, 5000 ms)], independently derived from MAC, epoch and sequence. For 60 s the range is 60–63 s; for 180 s, 180–185 s; for 600 s, 600–605 s. This is measured from the start of snapshot preparation, not completion, and driver/budget/association constraints can delay actual delivery further. The addition modestly lowers average periodic traffic. Early delta events retain their existing cadence rules; periodic refresh remains separate from ordinary delta-only events. Explicit requests, discovery and migration deadlines retain existing behavior. The retry backoff for verified associated snapshots (outside channel trials) selects an offset from zero through a window of 250–2000 ms, scaled using estimated airtime of the first frame; the sealed retry identity and ACK deadline remain unchanged. The design has no guarantee that peers select different delays or that longer multipart traffic does not overlap.

Optional node configuration (default true):

```yaml
lora_api_node:
  traffic_spacing: true
```

False restores the previous period and snapshot retry scheduling. Legacy unassociated operation is not changed by this setting.

## Gateway scheduling
ACKs and join offers retain precedence. Within ordinary scheduling, queued Cover/Valve STOP on a peer with no already sealed command is considered before ordinary jobs; ordinary command jobs are considered before background survey probes/retries. The shared radio guard, fragment assembly and airtime limits remain authoritative. No already sealed command is preempted or mutated; STOP is not an emergency stop. The round-robin cursor moves after a started transmission rather than each idle iteration, so a busy/idle loop frequency cannot itself change the next starting peer. This is not a fairness guarantee across different priority classes or a bounded latency guarantee. A survey already sealed for the same peer cannot be preempted.

## Local qualification and limits
The focused host test evaluates eight identities across 1000 sequences (8000 intervals), bounded offsets, PHY-dependent retry windows, wrap-safe deadlines and cursor rotation. At the 180 s nominal interval, 997 of 1000 sets had eight different millisecond offsets; mean addition 2480 ms. Different start times are not proof of non-overlapping frames. Existing transport simulation models delivery and half-duplex admission, not physical collision/capture. A dedicated two-node case exercises both actual node schedulers and ordinary command queues. Refer to the release test log for actual results. ESPHome/ESP32 target build, measured collision rate, latency, throughput, multi-node physical load and energy remain unqualified. No continuous closed-loop power control is added in this increment.

## Next
Coordinated Adaptive Network: explicit trials, valid evidence, all-member policy admission, verified rollback; separate operations and do not automatically apply a recommendation before qualification. Also retain future work on adaptive power commitment, stronger per-node credentials and actual RF traffic measurement.
