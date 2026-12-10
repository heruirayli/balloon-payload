import { Component, type ReactNode } from "react";

interface State {
  failed: boolean;
}

// Shows a message instead of a blank page if the map or 3D code fails to load
export class LoadGuard extends Component<{ children: ReactNode }, State> {
  state: State = { failed: false };

  static getDerivedStateFromError(): State {
    return { failed: true };
  }

  render() {
    if (this.state.failed) {
      return <div className="overlay">Couldn't load this view. Reload the page.</div>;
    }
    return this.props.children;
  }
}
