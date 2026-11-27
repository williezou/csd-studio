/**
 * 观察者层——观察者模式（Observer）：文档变更事件发布 / 订阅。
 *
 * `CsdEditor` 在每次文档被替换（编辑 / 撤销 / 重做）时发布 `{ document }` 事件，
 * 视图 / UI 订阅后据此刷新。发布者不关心订阅者是谁，订阅者可动态增删。
 */

import type { CsdDocument } from '../model/document.ts';

/** 文档变更事件。 */
export interface DocumentChangedEvent {
  readonly document: CsdDocument;
}

export type DocumentChangeListener = (event: DocumentChangedEvent) => void;

export class ChangeObserver {
  private readonly listeners = new Set<DocumentChangeListener>();

  /** 订阅变更；返回取消订阅函数。 */
  subscribe(listener: DocumentChangeListener): () => void {
    this.listeners.add(listener);
    return () => {
      this.listeners.delete(listener);
    };
  }

  /** 发布变更事件。 */
  notify(event: DocumentChangedEvent): void {
    for (const listener of this.listeners) {
      listener(event);
    }
  }
}
