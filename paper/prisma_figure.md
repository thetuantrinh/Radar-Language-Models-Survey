# Fig. 2: PRISMA 2020 flow of the systematic mapping review (Sec. I-B): OpenAlex searched on 2026-09-06 and Semantic Scholar on 2026-11-18, both restricted to publications up to 2026-09-06, identical screening rules, a sensitivity arm re-screening every record excluded only by the title rule, and dual eligibility assessment (scripted rule and LLM-assisted, author-verified assessment). A study reached by more than one arm is counted once.

*As typeset in the manuscript (source `prisma_figure.tex`). Reference numbers in brackets are those of the manuscript.*

```mermaid
flowchart TD
  subgraph identification["Identification"]
    oa["<b>OpenAlex</b> (n = 2127)<br> duplicates removed 7"]
    s2["<b>Semantic Scholar</b> (n = 1197)<br> unique records 1195"]
  end
  subgraph screening["Screening"]
    scr["<b>Screened</b> (n = 2120)<br> two rule-based passes; excluded 1762, of which 606 only for lacking a radar term in the title"]
    scr2["<b>Screened</b>, same rules<br> excluded 920; kept 275, of which 232 already in the OpenAlex set"]
  end
  subgraph eligibility["Eligibility"]
    el["<b>Assessed for eligibility</b> (n = 874): OpenAlex 358, Semantic Scholar only 43, title-rule sensitivity arm 473 (re-screened from the 606). Rule-based decision (OpenAlex) and blind second assessment of all records; 37 disagreements on inclusion adjudicated at full text where obtainable"]
    ex["<b>Excluded</b> (n = 781)<br> (i) no radar input: 357<br> (ii)–(iii) no active language coupling: 333<br> (iv) radar not primary: 76<br> duplicate report: 11<br> not assessable: 4"]
  end
  subgraph included["Included"]
    inc["<b>Included</b>: 93 reports → <b>81 studies</b> after merging versions of one system. Reached through the OpenAlex screened set 61, Semantic Scholar only 11, title-rule arm only 9. All audited at study level: 51 full text (41 F, 10 P), 30 abstract only"]
  end
  oa --> scr
  s2 --> scr2
  scr --> el
  scr2 --> el
  el --> inc
  el -.-> ex
```

**Identification**

- **OpenAlex** (n = 2127);  duplicates removed 7
- **Semantic Scholar** (n = 1197);  unique records 1195

**Screening**

- **Screened** (n = 2120);  two rule-based passes; excluded 1762, of which 606 only for lacking a radar term in the title
- **Screened**, same rules;  excluded 920; kept 275, of which 232 already in the OpenAlex set

**Eligibility**

- **Assessed for eligibility** (n = 874): OpenAlex 358, Semantic Scholar only 43, title-rule sensitivity arm 473 (re-screened from the 606). Rule-based decision (OpenAlex) and blind second assessment of all records; 37 disagreements on inclusion adjudicated at full text where obtainable
- **Excluded** (n = 781);  (i) no radar input: 357;  (ii)–(iii) no active language coupling: 333;  (iv) radar not primary: 76;  duplicate report: 11;  not assessable: 4

**Included**

- **Included**: 93 reports → **81 studies** after merging versions of one system. Reached through the OpenAlex screened set 61, Semantic Scholar only 11, title-rule arm only 9. All audited at study level: 51 full text (41 F, 10 P), 30 abstract only
