#!/bin/bash
# Mebuki プロジェクト初期セットアップスクリプト
# 使い方: bash setup.sh

set -e
echo "🌱 Mebuki セットアップ開始"

# ===== Git初期化 =====
if [ ! -d ".git" ]; then
  git init
  git add .
  git commit -m "chore: initial commit"
  echo "✅ Git初期化完了"
else
  echo "ℹ️  Gitはすでに初期化済み"
fi

# ===== Gitブランチ =====
git checkout -b develop 2>/dev/null || echo "ℹ️  developブランチはすでに存在"

# ===== Claude Code =====
if ! command -v claude &> /dev/null; then
  echo "📦 Claude Codeをインストール中..."
  npm install -g @anthropic-ai/claude-code
  echo "✅ Claude Codeインストール完了"
else
  echo "✅ Claude Codeはすでにインストール済み: $(claude --version)"
fi

echo ""
echo "🎉 セットアップ完了！"
echo ""
echo "次のステップ:"
echo "  1. VSCodeで mebuki.code-workspace を開く"
echo "  2. GitHubにリポジトリを作成して push"
echo "     git remote add origin https://github.com/<user>/mebuki.git"
echo "     git push -u origin develop"
echo "  3. Claude Codeを起動: claude"
