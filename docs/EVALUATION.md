# Rainbow Evaluation

## Summary

Rainbow's default evaluation is classical and tapered. Every term is computed
for both colours; the white score is `white_terms - black_terms`, interpolated
between middlegame and endgame by phase, with a small tempo bonus and a
phase-scaled endgame mop-up term. The evaluator returns a score from the side
to move's point of view.

Phase weights are knight 1, bishop 1, rook 2, queen 4. The starting position
has phase 24. Interpolation:

```
score = (mg * phase + eg * (24 - phase)) / 24
```

Pawn attack maps for both colours are built once per evaluation and shared by
the piece, pawn and king-safety terms.

The evaluator is a class (`Evaluator`) with a private optional NNUE network.
The public `evaluate(board)` returns side-to-move centipawns. The search calls
`Evaluator::evaluate` for static values and quiescence stand-pat scores.

## Material

| Piece | Middlegame | Endgame |
|---|---:|---:|
| Pawn | 100 | 120 |
| Knight | 320 | 300 |
| Bishop | 330 | 320 |
| Rook | 500 | 520 |
| Queen | 900 | 950 |

No piece-specific nonlinear material terms exist yet.

## Piece-square tables

Each piece type has a middlegame and an endgame table. Tables are written
visually from rank 8 to rank 1. White reads an index through `sq ^ 56`; black
reads the square directly, which mirrors the table vertically.

The tables favour central knights and bishops, advanced central pawns, rooks on
the seventh rank and an active endgame king. The middlegame king table rewards
a sheltered king on the back rank.

## Mobility

Mobility is the number of squares a non-pawn piece attacks that are not
occupied by its own pieces, multiplied by a per-piece weight:

| Piece | MG weight | EG weight |
|---|---:|---:|
| Knight | 4 | 4 |
| Bishop | 3 | 3 |
| Rook | 2 | 4 |
| Queen | 1 | 2 |

## Bishop pair

Two or more bishops receive +30 middlegame and +45 endgame.

## Outposts

A knight or bishop on relative rank 3-5 (using the side's own perspective) that
is not attacked by any enemy pawn and is defended by a friendly pawn receives:

- knight: +22 MG, +12 EG;
- bishop: +10 MG, +8 EG.

## Rook activity

For each rook, look at its file's pawns:

- no friendly pawns and no enemy pawns (open file): +20 MG, +12 EG;
- no friendly pawns but enemy pawns present (semi-open file): +10 MG, +6 EG;
- rook on the opponent's second rank (relative rank 7, index 6): +15 MG,
  +25 EG;
- connected rooks (two friendly rooks attack each other along a rank or file):
  +10 MG, +8 EG once per side.

## Pawn structure

`src/evaluation/pawn_structure.cpp`:

- Doubled pawn: -12 MG, -24 EG for each extra pawn on a file beyond the first.
- Isolated pawn: -14 MG, -18 EG when no friendly pawn is on an adjacent file.
- Pawn islands: -8 MG, -12 EG for each island beyond the first (islands are
  groups of adjacent files containing at least one friendly pawn).
- Supported pawn: +4 MG, +2 EG when a friendly pawn defends the pawn's square.
- Connected passed pawn: +10 MG, +22 EG when an adjacent-file friendly pawn is
  within one relative rank of the passer.
- Passed pawn: no enemy pawn on the same or adjacent file ahead of it. Bonus by
  relative rank:

| Relative rank | 2 | 3 | 4 | 5 | 6 | 7 |
|---|---:|---:|---:|---:|---:|---:|
| MG | 2 | 6 | 12 | 24 | 42 | 70 |
| EG | 6 | 15 | 32 | 60 | 105 | 170 |

For advanced passers (relative rank 4 or more), endgame king proximity is
added. Let `ownDistance` be the Manhattan distance from the friendly king to
the promotion square and `enemyDistance` the same for the enemy king. The term
is `(enemyDistance - ownDistance) * relativeRank`, contributing
`clamp(term / 2, -40, 40)` MG and `clamp(term * 2, -120, 120)` EG. This rewards
escorting the passer and penalises a defender that is far from the promotion
square.

## Space

A friendly pawn on files c-f on relative ranks 4-6 gives +8 MG and +3 EG. This
is a small central-space term, not a full safe-square calculation.

## King safety

`src/evaluation/king_safety.cpp` has two independent parts.

### Pawn shelter

For files kingFile-1 .. kingFile+1, look up to two ranks ahead of the king for
a friendly pawn:

- pawn one rank ahead: +14 MG, +5 EG;
- pawn two ranks ahead: +8 MG, +3 EG;
- no friendly pawn found on that wing file: -16 MG on the king's file, -8 MG on
  an adjacent file.

A king on the c/d/e/f files receives -12 MG for being in the centre. There is
no separate open-file penalty beyond the missing-pawn shelter term.

### Enemy attack pressure

The king ring is the king's square plus its adjacent squares.

- Enemy pawn attacks on the ring add `2 * hits` to units and count as attackers.
- For every enemy knight, bishop, rook and queen, count how many ring squares it
  attacks: `units += hits * weight`, with knight 4, bishop 3, rook 4, queen 7;
  `attackers++` if the piece hits the ring at least once.

With units > 0:

```
danger = units * units / 10 + units
if attackers >= 2: danger += attackers * 6
danger = min(danger, 500)
score -= danger (MG), danger / 4 (EG)
```

King safety is symmetric and applies to both kings independently.

## Endgame mop-up

When one side has only a king and the other side has at least one queen or
rook, the stronger side gets a mop-up score for driving the lone king toward
the edge and bringing its own king closer:

```
edgeDistance = min(file, 7-file) + min(rank, 7-rank)  // 0 corner .. 6 centre
kingDistance = Manhattan distance between the two kings
mop = (6 - edgeDistance) * 18 + (14 - kingDistance) * 8
```

`mopUpBonus(WHITE) - mopUpBonus(BLACK)` is scaled by `(24 - phase) / 24` and
added to white's score. This is an evaluation guide for conversion, not a
tablebase or a proof of a win.

## Tempo

The side to move gets +10 cp from white's perspective when white is to move,
and -10 cp when black is to move.

## Drawish positions

Search returns 0 for fifty-move, insufficient-material and repetition draws
before calling the evaluator. There is no explicit evaluation scaling for
opposite-coloured bishops or fortress positions.

## NNUE subsystem

### Status

The NNUE subsystem is implemented and unit-tested, but **no trained network
is bundled**. The classical evaluator remains active unless a valid file is
loaded with `setoption name EvalFile value <path>`. No Elo claim is made for
the NNUE path.

### Network shape

```
inputs:  768 = perspective colour (2) x piece type (6) x square (64)
hidden:  128, clipped ReLU activation in [0, 255]
outputs: 1, centipawns when divided by 65536
```

Feature indexing uses the side to move as perspective:

- `relColor = (pieceColor == perspective) ? 0 : 1`
- `relSq = perspective == WHITE ? (sq ^ 56) : sq`
- `feature = relColor * 384 + (pieceType - 1) * 64 + relSq`

### File format `RNBWNN01`

All multi-byte values are little-endian. No padding.

| Offset | Type | Field |
|---:|---|---|
| 0 | char[8] | magic `RNBWNN01` |
| 8 | uint32 | version = 1 |
| 12 | uint32 | inputs = 768 |
| 16 | uint32 | hidden = 128 |
| 20 | uint32 | outputs = 1 |
| 24 | int32[128] | hidden biases |
| 536 | int16[768 * 128] | first-layer weights, feature-major |
| 197144 | int32[128] | output weights |
| 197656 | int32 | output bias |

Total size is 197,660 bytes. The loader rejects any other size, magic, version
or shape.

### Forward pass

```
acc[h] = bias1[h] + sum over occupied squares w1[feature(sq)][h]
act[h] = clamp(acc[h], 0, 255)
sum    = bias2 + sum act[h] * w2[h]
score_perspective = sum / 65536
white_score = perspective == WHITE ? score_perspective : -score_perspective
```

Input weights are quantized, so a network trained in floating point must be
converted by the trainer to this layout. Rainbow does not ship a trainer yet.

### Known NNUE limitations

- Full accumulator rebuild for every evaluation; no incremental add/subtract.
- No perspective accumulator reuse between both colours.
- No SIMD or sparse input optimisation.
- The path is regularised only by synthetic unit-test weights. A trained
  network and controlled matches are required before it can be considered
  competitive.
