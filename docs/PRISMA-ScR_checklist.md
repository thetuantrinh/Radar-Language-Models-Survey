# PRISMA-ScR checklist — systematic mapping review of radar–language models

Reporting checklist for the revised manuscript (PRISMA extension for scoping
reviews, Tricco et al., *Ann. Intern. Med.* 169(7):467–473, 2018; flow diagram
per PRISMA 2020). "Location" refers to the revised manuscript. Items that are
not met are stated as such.

| # | Item | Reported? | Location |
|---|------|-----------|----------|
| 1 | Title identifies the report as a scoping/mapping review | Yes | Title ("A Systematic Mapping Review") |
| 2 | Structured summary | Yes | Abstract |
| 3 | Rationale | Yes | Sec. I (motivation, prior surveys, Table I) |
| 4 | Objectives | Yes | Sec. I; Sec. I-C (contributions) |
| 5 | Protocol and registration | **No protocol registered** — stated explicitly; rules introduced in the revision are listed | Sec. I-B ("Protocol") |
| 6 | Eligibility criteria | Yes | Sec. I-A (criteria (i)–(iv), operational rules, unit of inclusion) |
| 7 | Information sources (with dates) | Yes | Sec. I-B ("Search"): OpenAlex searched 2026-09-06; Semantic Scholar searched 2026-11-18, restricted to publications up to 2026-09-06 |
| 8 | Full search strategy | Yes | Sec. I-B (Boolean query verbatim) |
| 9 | Selection of sources of evidence | Yes | Sec. I-B ("Screening", "Eligibility and dual assessment"); Fig. 2 |
| 10 | Data charting process | Yes | Sec. I-B ("Study-level audit"); `corpus_audit.csv`; second assessment: LLM first pass (Claude Opus 5.5), every decision verified by an author; disagreements adjudicated (prompts in `docs/llm_screening_protocol.md`) |
| 11 | Data items | Yes | Sec. III (L/M/T definitions and coding rules); Sec. IV-B (R1–R4 rubric) |
| 12 | Critical appraisal of individual sources | Partly — reporting practice appraised (R1–R4), not risk of bias | Sec. IV-B |
| 13 | Synthesis of results | Yes | Sec. III-D (marginals, Wilson intervals, permutation null), Sec. IV |
| 14 | Selection of sources of evidence (results) | Yes | Fig. 2 (counts and exclusion reasons at each stage) |
| 15 | Characteristics of sources of evidence | Yes | Table II; `corpus_audit.csv` |
| 16 | Critical appraisal within sources | Partly | Sec. IV-B; Table IX |
| 17 | Results of individual sources | Yes | Table II; Table IX; `corpus_audit.csv` |
| 18 | Synthesis of results | Yes | Tables V, VI, X; Sec. III-D, IV-B, IV-E |
| 19 | Summary of evidence | Yes | Sec. VII |
| 20 | Limitations | Yes | Sec. V-B (seven constraints, including coding reliability of abstract-only studies) |
| 21 | Conclusions | Yes | Sec. VII |
| 22 | Funding | Yes | Acknowledgment |

## Rules introduced during the revision (not pre-specified)

* Operational decision rules for criteria (ii)–(iii) and (iv), the
  configuration clause and the treatment of benchmarks (Sec. I-A).
* The second index (Semantic Scholar) and the date restriction that aligns it
  with the OpenAlex search date.
* The title-rule sensitivity arm.
* The second eligibility assessment (LLM first pass, every decision verified by an author) and
  author adjudication of all disagreements on inclusion.
* The full-text study-level audit and the coding rules "L is coded by what
  enters the language-coupled model" and "T is coded by the form of the output".
