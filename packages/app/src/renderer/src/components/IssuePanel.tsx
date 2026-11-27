import type { LintIssue } from '../../../shared/ipc';

interface IssuePanelProps {
  issues: LintIssue[];
}

export function IssuePanel(props: IssuePanelProps) {
  if (props.issues.length === 0) return null;
  return (
    <div className="issues">
      <div className="issues-header">规范告警（{props.issues.length}）</div>
      <ul className="issues-list">
        {props.issues.map((issue, index) => (
          <li key={index} className="issue-item">
            <span className="issue-rule">{issue.rule}</span>
            <span className="issue-node">{issue.nodeName}</span>
            {issue.ctype && <span className="issue-ctype">({issue.ctype})</span>}
            <span className="issue-msg">{issue.message}</span>
          </li>
        ))}
      </ul>
    </div>
  );
}
