# The HTTP client of the e2e stack; the test is copied in, no host directory
# is mounted.
FROM python:3.12-slim
WORKDIR /tests
COPY test_http.py .
CMD ["python", "-u", "test_http.py"]
