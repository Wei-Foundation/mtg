#!/usr/bin/env bash
# 一键提交并推送 Wei-Foundation/mtg
#
# 用法：
#   ./push.sh "提交说明"    提交当前全部改动并推送
#   ./push.sh               工作区干净时直接推送（有改动会拒绝）
#
# 说明：fastgithub 通过劫持 github.com:443 工作，必须清掉 shell 里的
# HTTP(S)_PROXY 才能直连；它用本地证书，故本次推送关闭 TLS 校验。

set -u
cd "$(dirname "$0")" || exit 1

REMOTE_URL=$(git remote get-url origin 2>/dev/null)
case "$REMOTE_URL" in
  *Wei-Foundation/mtg.git*) ;;
  *) echo "警告：origin 不是 Wei-Foundation/mtg.git（当前：${REMOTE_URL:-无}）" >&2 ;;
esac

BRANCH=$(git symbolic-ref --short HEAD 2>/dev/null) || { echo "不在任何分支上" >&2; exit 1; }

if [ -n "$(git status --porcelain)" ]; then
  if [ $# -eq 0 ]; then
    echo "工作区有未提交改动，请附带提交说明：./push.sh \"说明\"" >&2
    git status --short >&2
    exit 1
  fi
  git add -A || exit 1
  git commit -m "$*" || exit 1
else
  echo "工作区干净，直接推送 $BRANCH。"
fi

# fastgithub 已接管 github.com，环境里的代理会让请求再次绕路
unset HTTP_PROXY HTTPS_PROXY http_proxy https_proxy ALL_PROXY all_proxy

echo "推送 $BRANCH -> $REMOTE_URL ..."
git -c http.sslVerify=false \
    -c http.lowSpeedLimit=0 \
    -c http.lowSpeedTime=600 \
    push origin "$BRANCH"
RC=$?

if [ $RC -ne 0 ]; then
  echo "推送失败（退出码 $RC）。先确认 fastgithub 已启动，再重试。" >&2
  exit $RC
fi

echo "完成：$(git log --oneline -1)"
