# Data

> **Coming soon:** the three `.csv` files of the study-level record (`data/corpus_audit.csv`,
> `data/screening/prisma_assessment.csv`, `data/screening/arm_disagreements.csv`) are submitted with the
> manuscript as supplementary material and will be published here on acceptance. The dictionary below
> describes them so that they can be read as soon as they appear.

## `corpus_audit.csv`

One row per study: the 81 included studies and those removed or found outside the search window
(97 rows).
Written by `scripts/build_audit.py`; filter on `include == True` for the corpus.

| Column(s) | Meaning |
|---|---|
| `name` | Study name used in the manuscript. |
| `bibkey` | BibTeX key in the manuscript's bibliography. |
| `title` | Title of the paper. |
| `arm` | Retrieval route through which the study entered: submitted corpus, OpenAlex eligibility re-assessment, title-rule sensitivity re-screen, or Semantic Scholar. |
| `decision` | Final decision: include, excl_i / excl_ii / excl_iv (failed criterion), outside_window (published after the search date). |
| `include` | True for the studies counted in the review. |
| `ruling` | Authors' ruling where an auditor's proposal was overridden or a special rule applied, with the reason. |
| `criteria_notes` | How criteria (i)–(iv) were decided, with evidence. |
| `family` | instrumentation or sar_remote_sensing. |
| `contribution_type` | method, dataset_with_baseline_model, benchmark_evaluation or system_application. |
| `venue`, `venue_short`, `venue_kind`, `year`, `year_short`, `doi`, `peer_reviewed` | Bibliographic data as verified. |
| `hardware_band`, `band_short`, `task`, `domain` | Radar hardware or band, task and application domain as reported. |
| `evidence_level` | full_text or abstract_only. |
| `text_version` | Version read: version_of_record, accepted_or_camera_ready, only_version, preprint_of_published, or abstract_only. |
| `sources_inspected` | Every source examined (URL or file), what it was and whether it was readable. |
| `L`, `M`, `T` | Taxonomy codes. |
| `L_evidence`, `M_evidence`, `T_evidence` | Quoted evidence for each code. |
| `L_prev`, `M_prev`, `T_prev` | Codes in the first submission (new = not in it). |
| `coherent_data_held`, `L2_subtype`, `representation_motivation`, `motivation_quote` | Whether the authors held coherent (phase-preserving) data, the L2 sub-type, and the stated reason for the chosen representation, with a quote. |
| `info_retained`, `info_discarded` | Information kept and discarded by the representation fed to the language model. |
| `R1`, `R2`, `R3`, `R4` | Reporting items: 1 reported, 0 otherwise (read with the status columns). |
| `R1_status` … `R4_status` | reported, checked_not_reported or not_assessable. |
| `R1_evidence` … `R4_evidence` | Quoted evidence, or the terms searched and the result tables read when an item is absent. |
| `R2_n_snr_levels` | Number of controlled SNR levels at which the final output of a radar task is reported. |
| `R3_reference_standard`, `R3_curve_or_residual` | The two parts of R3; both are required. |
| `params`, `latency`, `measured_on_device` | Model size, timing and whether measured on an embedded target, as reported. |
| `found_openalex`, `found_s2` | Whether the study was reached through each index (capture–recapture). |
| `baseline_note` | Not used in this version (empty). |

## `screening/`

| File | Content |
|---|---|
| `prisma_assessment.csv` | Scripted-rule decision for every OpenAlex record (criteria (i)–(iv), in order). |
| `sens_candidates.json` | Records of the title-rule sensitivity arm (record id `TR` + index). |
| `s2_new_candidates.json`, `s2_screened.json` | Semantic Scholar-only records and the screened Semantic Scholar set. |
| `elig.json` | LLM-assisted second assessment of every record: decision, reason, confidence; each verified by an author. |
| `candidates.json`, `adjudicated.json` | Records proposed for inclusion from the title-rule and Semantic Scholar routes, and their full-text adjudication. |
| `arm_disagreements.csv` | Records on which the scripted rule and the LLM-assisted assessment disagree on those two routes, with both decisions and the final one (written by `scripts/cross_check_arms.py`). |

## `audit/`

| File | Content |
|---|---|
| `audit.json` | Full-text audit entries of the studies of the first submission. |
| `r2_audit_A.json`, `r2_audit_B.json` | Full-text re-audit of R1–R4 for the studies added in the first revision. |
| `corpus_manifest.json`, `name2key.json` | Study metadata and BibTeX keys of the first submission. |
| `domain_counts.json` | Background-literature counts per radar domain (Sec. II). |

Local file paths in the records are replaced by `<scratch>`.
