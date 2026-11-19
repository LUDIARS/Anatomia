import { mkdtempSync, mkdirSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';

const { run } = vi.hoisted(() => ({ run: vi.fn() }));
vi.mock('../util.mjs', async (importOriginal) => ({ ...await importOriginal(), run }));
vi.mock('../workspace.mjs', () => ({
  resetTo: vi.fn(),
  captureDiff: vi.fn(() => 'test diff'),
}));

describe('eval Claude model selection', () => {
  let root;
  let roleMap;

  beforeEach(() => {
    vi.resetModules();
    root = mkdtempSync(join(tmpdir(), 'an-eval-'));
    roleMap = join(root, 'roles.json');
    writeFileSync(roleMap, JSON.stringify({
      schemaVersion: 1,
      roles: { claude: { haiku: 'claude-test-haiku', opus: 'claude-test-opus' } },
    }));
    mkdirSync(join(root, 'task'));
    writeFileSync(join(root, 'task', 'test.md'), 'test prompt');
    writeFileSync(join(root, 'task', 'test.rubric.json'), '{}');
    vi.stubEnv('EVAL_ROOT', root);
    vi.stubEnv('EVAL_TASK', 'test');
    vi.stubEnv('EVAL_MODELS', undefined);
    vi.stubEnv('EVAL_GRADER_MODEL', undefined);
    vi.stubEnv('LUDIARS_MODEL_ROLES_FILE', roleMap);
    vi.stubEnv('LUDIARS_ONESHOT_MODEL_HAIKU', undefined);
    vi.stubEnv('LUDIARS_ONESHOT_MODEL_OPUS', undefined);
    run.mockReset().mockResolvedValue({
      code: 0,
      stdout: JSON.stringify([{ type: 'result', result: '{}' }]),
    });
  });

  afterEach(() => {
    vi.unstubAllEnvs();
    rmSync(root, { recursive: true, force: true });
  });

  it('resolves the default run and grader roles at their CLI boundaries', async () => {
    const { config } = await import('../../config.mjs');
    const { executeRun } = await import('../run.mjs');
    const { gradeRun } = await import('../grade.mjs');
    expect(config.models).toEqual(['haiku', 'sonnet', 'opus']);
    expect(config.graderModel).toBe('opus');

    const record = await executeRun({ runId: 'default', arm: 'off', model: config.models[0], base: 'base' });
    expect(record.model).toBe('claude-test-haiku');
    await gradeRun(record);
    expect(run.mock.calls.map(([, args]) => args[args.indexOf('--model') + 1]))
      .toEqual(['claude-test-haiku', 'claude-test-opus']);
  });

  it('passes explicit run and grader IDs through without a role map', async () => {
    vi.stubEnv('EVAL_MODELS', 'claude-test-run');
    vi.stubEnv('EVAL_GRADER_MODEL', 'claude-test-grader');
    vi.stubEnv('LUDIARS_MODEL_ROLES_FILE', join(root, 'missing.json'));
    const { config } = await import('../../config.mjs');
    const { executeRun } = await import('../run.mjs');
    const { gradeRun } = await import('../grade.mjs');

    const record = await executeRun({ runId: 'pinned', arm: 'off', model: config.models[0], base: 'base' });
    expect(record.model).toBe('claude-test-run');
    await gradeRun(record);
    expect(run.mock.calls.map(([, args]) => args[args.indexOf('--model') + 1]))
      .toEqual(['claude-test-run', 'claude-test-grader']);
  });
});
