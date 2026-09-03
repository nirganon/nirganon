# Resume update — content to paste into your actual resume file

I don't have your resume's source (.docx/LaTeX/etc.), only the PDF you
shared — so I can't edit it in place. Below is the exact text for each
change; paste into your real source, matching its existing fonts/spacing.

## 1. Average score

EDUCATION → Ben Gurion University line:

> Current average score: 97.2

(was 97.7)

## 2. New PROJECTS section

Insert between EXPERIENCE and TECHNICAL SKILLS:

```
PROJECTS

Player Value Compare | github.com/nirganon/player-value-compare          2026
Personal Project
• Built a full-stack web app (React/TypeScript, FastAPI, PostgreSQL, Docker) comparing footballers'
  market-value history, including a from-scratch collision-avoidance algorithm for rendering overlapping
  chart markers directly on live data curves.
• Designed a rate-limit-aware, on-demand external-API enrichment pipeline (Wikidata SPARQL) that backfills
  missing historical records for players absent from the primary data source, without a costly batch-processing job.
• Navigated third-party data-licensing constraints by sourcing from a CC0-licensed community dataset instead
  of direct scraping, preserving full feature scope within legal and ethical bounds.
```

## 3. TECHNICAL SKILLS — additions

New, genuinely used in this project and not already on your resume:
**PostgreSQL**, **FastAPI**, **Docker Compose** (upgrade from bare "Docker"
— this project is multi-container: Postgres + API + a scheduled sync job),
**SPARQL** (query language for Wikidata's graph database — a distinctive
one, worth keeping visible rather than folding away), and **DuckDB**
(used to query remote CSVs directly without downloading them first — a
nice, less-common one that signals real data-engineering exposure).

Suggested updated lines:

```
Programming Languages: Python, C++, Java, SQL, TypeScript, Scheme

Tools & Technologies: Linux, Docker, Docker Compose, AWS, Jenkins, Selenium, Postman, Jira, REST API,
SDK Integration, React, FastAPI, PostgreSQL, DuckDB, SPARQL, LaTeX
```

(Programming Languages didn't need additions — Python, SQL, and TypeScript
were already listed and are exactly what this project used.)
