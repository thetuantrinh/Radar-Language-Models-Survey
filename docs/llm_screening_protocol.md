# LLM-assisted second eligibility assessment: protocol and prompts

Model: Claude Opus 5.5 (`claude-opus-5-5`), run 2026-11-18 through a Claude Code workflow (prompts below are verbatim).

* Records: all records assessed for eligibility (OpenAlex, Semantic Scholar-only, title-rule arm), 916 in total, 874 of them inside the search window; 14 batch files of about 65 records, shuffled across routes.
* Input per record: rid, title, year, type, venue, abstract. No earlier decision; no web search.
* Output per record: decision (include | excl_i | excl_ii | excl_iv | not_assessable), a one-sentence reason, confidence (high | medium | low). Decisions: `data/screening/elig.json`.
* Role: first-pass second assessor. An author read every decision and reason and confirmed or overrode it. Records proposed for inclusion from the title-rule and Semantic Scholar routes were checked at full text (model draft, author decision): `data/screening/candidates.json`, `data/screening/adjudicated.json`.

## Eligibility prompt (identical for every batch)

```text
You are an independent second assessor for the eligibility stage of a systematic review of radar-language models (IEEE TIM revision). Assess EVERY record in <batch file> (a JSON list of records with rid, title, year, type, venue, abstract) on its TITLE AND ABSTRACT ONLY, against the criteria below. You are blind to any earlier decision; do not search the web for these records. Read the file with the Read tool (or "cat").
[CRITERIA, below]
Additional guidance: a survey/review/tutorial is excl_ii. Radar foundation models without a language backbone are excl_ii. Communication-only ISAC/beam/channel work is excl_i unless radar echoes/measurements are the model input. A record that uses radar plus a co-equal camera/LiDAR/optical feature stream at inference is excl_iv. Judge only what the title/abstract supports; when the abstract leaves a criterion genuinely open but the record plausibly qualifies, decide "include" with confidence "low" (recall-oriented), and say what is unclear. Records with an empty abstract whose title cannot settle eligibility are not_assessable.
Return one decision for EVERY rid in the file (the file holds about 70 records; do not skip any).
```

## CRITERIA

```text
INCLUSION CRITERIA (a record is a radar-language framework, "RLM", only if it meets ALL; apply in order (i), (ii)+(iii), (iv); the first failure decides):
(i) RADAR INPUT: the model directly ingests radar-derived measurements: raw I/Q or ADC samples, radar cube / array snapshots, range/Doppler/angle maps, micro-Doppler spectrograms, HRRP range profiles, impulse-UWB pulse streams, focused SAR / InSAR / PolSAR imagery, radar point clouds, radar-derived physical scalars (RCS, permittivity, reflection coefficient), or intercepted radar waveforms / jamming / LPI signals (EW). FAILS (i): no radar measurement as input; acronym collisions ("RADAR" as a name, SAR = structure-activity relationship, etc.); WiFi-CSI-only sensing; pure communication quantities (channel/beam/link/resource optimisation) unless radar measurements are processed directly; radar used only as supervision labels for a camera model; non-radar remote sensing (optical, multispectral, radiance).
(ii)+(iii) LANGUAGE COUPLING: a cross-modal alignment / tokenization mechanism connects the radar representation to a language or vision-language backbone (LLM, VLM, MLLM, or a text encoder in a radar-text contrastive model) that produces language / text-conditioned output or reasoning. Mechanism classes: M1 contrastive radar-text dual encoder (CLIP-style shared embedding, zero-shot matching against text embeddings); M2 continuous projection of radar features into the LM/VLM token or embedding space (incl. fine-tuning a VLM whose vision encoder+projector ingests radar images); M3 discrete codebook / VQ tokenization into LM vocabulary; M4a serialization of estimated physical scalars/descriptors into prompts, often with retrieval (RAG); M4b prompt orchestration of a frozen off-the-shelf (V)LM on rendered radar images/data without paired training. FAILS: no language backbone (encoder-only / masked-autoencoder / SAM / segmentation / detection foundation models), surveys, reviews, position papers, research statements, or language mentioned only rhetorically.
(iv) RADAR PRIMARY (operational rule): at inference the language-coupled model's SENSING input is radar-derived only, OR every non-radar stream is auxiliary, meaning it is used only for training supervision/annotation, or only to select/crop/gate where the radar measurement is taken while the reported measurand is computed from radar alone. FAILS (iv): a non-radar sensor stream (camera/RGB image, LiDAR, GPS, IMU, optical/multispectral imagery, infrared, audio) enters the model AT INFERENCE as a feature input that contributes to the reported output.
Decision vocabulary: include | excl_i | excl_ii (covers (ii) and (iii)) | excl_iv | not_assessable (no abstract and the title cannot settle it).
```

## Full-text verification prompt (proposed inclusions from the TR and S2 routes)

```text
You are verifying possible MISSED studies for a systematic review of radar-language models (IEEE TIM revision). A title/abstract screener flagged the records below as possibly eligible. They come from (TR) records the original search excluded only because the title lacked a radar term, or (S2) records found only in a second index (Semantic Scholar). Record details (title, abstract, year, venue) are in the JSON files ${SP}/batches/elig_*.json — find each rid there (use Grep for the rid).
Flagged rids: ${JSON.stringify(ch.map(c => ({ rid: c.rid, screener_reason: c.reason })))}

For each: locate the paper (DOI / arXiv / publisher) and read the full text where obtainable, then decide finally under the criteria. Also check whether it is a DUPLICATE of a study already in the corpus (corpus list with titles: ${SP}/batches/corpus_manifest.json) — e.g. a preprint/journal version of the same system — and if so give final_decision duplicate_of_corpus and name it. For included records give L/M/T codes and family (instrumentation vs SAR remote sensing) using the definitions in the criteria (L1 raw I/Q; L2 2D maps/spectrograms/HRRP/SAR imagery; L3 point clouds; L4 physics scalars; T1 detection/recognition, T2 grounding, T3 kinematic/behavioural/captioning/VQA, T4 material/parameter, T5 waveform/modulation, T6 control); otherwise put "n/a" in those fields.
${ACCESS}
${UNTRUSTED}
${CRITERIA}
```

## Output schema

```js
const ELIG_SCHEMA = {
  type: 'object',
  properties: {
    decisions: {
      type: 'array',
      items: {
        type: 'object',
        properties: {
          rid: { type: 'string' },
          decision: { type: 'string', enum: ['include', 'excl_i', 'excl_ii', 'excl_iv', 'not_assessable'] },
          reason: { type: 'string', description: 'one short sentence naming the deciding criterion' },
          confidence: { type: 'string', enum: ['high', 'medium', 'low'] },
        },
        required: ['rid', 'decision', 'reason', 'confidence'],
      },
    },
  },
  required: ['decisions'],
}
```
