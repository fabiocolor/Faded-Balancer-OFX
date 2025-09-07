#!/bin/bash
# FadedBalancer Pro - Automated Test Runner
# Runs comprehensive tests on both CPU and GPU plugin versions

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(dirname "$(dirname "$SCRIPT_DIR")")"
TESTS_DIR="$SCRIPT_DIR"
RESULTS_DIR="$PROJECT_ROOT/tests/results"

echo "=========================================="
echo "FadedBalancer Pro - Automated Test Suite"
echo "=========================================="
echo "Project Root: $PROJECT_ROOT"
echo "Tests Directory: $TESTS_DIR"
echo "Results Directory: $RESULTS_DIR"
echo ""

# Ensure Python 3 is available
if ! command -v python3 &> /dev/null; then
    echo "❌ Python 3 is required but not installed"
    exit 1
fi

# Check Python availability (no additional packages needed)
echo "📦 Checking Python environment..."
python3 --version

# Create results directory
mkdir -p "$RESULTS_DIR"

echo "🔍 Step 1: Binary Validation"
echo "----------------------------------------"
python3 "$TESTS_DIR/binary_validator.py"

echo ""
echo "🚀 Step 2: Comprehensive Plugin Testing"
echo "----------------------------------------"
python3 "$TESTS_DIR/plugin_tester.py"

echo ""
echo "📊 Step 3: Test Results Summary"
echo "----------------------------------------"

# Find the most recent test results
LATEST_SUMMARY=$(ls -t "$RESULTS_DIR"/test_summary_*.txt 2>/dev/null | head -n 1)
LATEST_REPORT=$(ls -t "$RESULTS_DIR"/test_report_*.json 2>/dev/null | head -n 1)

if [[ -f "$LATEST_SUMMARY" ]]; then
    echo "📋 Latest Test Summary:"
    cat "$LATEST_SUMMARY"
    echo ""
    echo "📄 Detailed Report: $LATEST_REPORT"
else
    echo "❌ No test results found"
fi

echo ""
echo "✅ Automated testing complete!"
echo "📁 Results saved in: $RESULTS_DIR"