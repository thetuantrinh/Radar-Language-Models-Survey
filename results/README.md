# Results written by the analysis scripts

| File | Content | Written by |
|---|---|---|
| [audit_numbers.md](audit_numbers.md) | Corpus, taxonomy, evidence-level and R1–R4 counts with intervals; eligibility agreement | `build_audit.py` |
| [flow_numbers.md](flow_numbers.md) | PRISMA flow counts | `emit_flow.py` |
| [arm_numbers.md](arm_numbers.md) | Scripted rule vs. LLM-assisted assessment on the title-rule and Semantic Scholar routes | `cross_check_arms.py` |
| [gum_numbers.md](gum_numbers.md) | GUM example: combined and expanded uncertainties | `emit_gum.py` |
| [gum_budget.md](gum_budget.md) | GUM budget table as written by the script | `emit_gum.py` |

The scripts write LaTeX macro files (`*.tex`), shown here as Markdown. The scripts and the `.tex` files are coming
soon; they are submitted with the manuscript as supplementary material, and `reproduce.py` checks that a fresh run
writes the same files.
