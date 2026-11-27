# NFC Security System: Spec Index (v0.2)

The spec is split into small files so a task reads only what it needs. **Do not read all of them.** Each task file in `docs/tasks/` lists exactly which spec files to load.

Items marked **[default]** in the spec were chosen by the author. Cross-references like "section 14" mean `docs/spec/14-*.md`.

| File | Contents |
|---|---|
| `docs/spec/01-goals.md` | Goals / non-goals |
| `docs/spec/02-hardware.md` | Hardware (native Wokwi parts, plus one custom chip) |
| `docs/spec/03-states.md` | System states |
| `docs/spec/04-params.md` | Behaviour parameters |
| `docs/spec/05-feedback.md` | Feedback (light, sound, display) |
| `docs/spec/06-cards.md` | NFC cards |
| `docs/spec/07-web-api.md` | Web UI and API (authoritative contract) |
| `docs/spec/08-event-log.md` | Event log |
| `docs/spec/09-architecture.md` | Firmware architecture |
| `docs/spec/10-testing.md` | Testing |
| `docs/spec/11-risks.md` | Risks and open items |
| `docs/spec/12-base-project.md` | Base project (start here, do not start from scratch) |
| `docs/spec/13-layout.md` | Repository layout |
| `docs/spec/14-lidar-chip.md` | Custom LiDAR chip: `tf-luna-sim` |
| `docs/spec/15-config.md` | Config constants (`config.h`) |
| `docs/spec/16-serial.md` | Serial protocol for tests |
| `docs/spec/17-acceptance.md` | Acceptance criteria (definition of done) |
| `docs/spec/18-build-order.md` | Build order (for the implementing agent) |

Process files: `PROGRESS.md` (status tracker), `CLAUDE.md` (agent rules), `docs/tasks/` (one file per task), `docs/PROMPTS.md` (prompts for every scenario), `docs/reviews/` (review output and fix prompts).
