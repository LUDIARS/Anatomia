/**
 * src/project/unknown-project.ts — the error for a project that is not registered.
 *
 * A type of its own, so that callers can tell "there is no such project" from
 * "the project is there, but analyzing it failed" without reading the message.
 */

export class UnknownProjectError extends Error {
  /** The id asked for; undefined when none was given and none is selected. */
  readonly projectId: string | undefined;

  constructor(projectId?: string) {
    super(projectId === undefined
      ? "ProjectManager: no project specified and none selected"
      : `ProjectManager: unknown project "${projectId}"`);
    this.name = "UnknownProjectError";
    this.projectId = projectId;
  }
}
