let result = checkOdometry()
precondition(result == "PASS", result)
precondition(checkHealth() == "PASS")
print(result)
